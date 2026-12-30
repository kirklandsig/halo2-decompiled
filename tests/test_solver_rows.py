"""Check how the physics solver's joint and contact builders translate limits,
friction and collisions into instructions for changing motion.

Start with test_solver_outputs_agree_with_retail at the end for the
comparison loop. The case function builds the two bodies and supplies
the arguments for each routine.

Other physics tests use solver_images for the two images, symbol for
address lookup and run_call to check the calling convention in Unicorn.

Requires Unicorn, the retail XBE and a full checker build.
Use HALO2_SOLVER_TEST_IMAGE to select another PE image with a matching
.map file. The tests keep no executable bytes. They generate the same
synthetic bodies and contacts for each seed.
On Windows, use pytest -p no:faulthandler for Unicorn's native JIT mapping.
"""
import itertools
import math
import os
import random
import struct
from contextlib import contextmanager
from pathlib import Path

import pytest

pytest.importorskip('unicorn')
from unicorn import Uc, UC_ARCH_X86, UC_HOOK_CODE, UC_MODE_32
from unicorn.x86_const import (
    UC_X86_REG_EAX, UC_X86_REG_EBX, UC_X86_REG_ECX, UC_X86_REG_EDX,
    UC_X86_REG_ESI, UC_X86_REG_EDI, UC_X86_REG_EBP, UC_X86_REG_ESP,
    UC_X86_REG_EIP, UC_X86_REG_EFLAGS, UC_X86_REG_FPCW, UC_X86_REG_FPTAG,
    UC_X86_REG_FPSW, UC_X86_REG_MXCSR,
)
from xbe import Xbe, ROOT, retail_xbe_path
from pe import Pe
from linkmap import LinkMap

HEAP, STACK, STOP = (0x10000000, 0x20000000, 0x30000000)
PAIR, INPUT, OUTPUT = (HEAP + 1024, HEAP + 1280, HEAP + 1792)
TERMS, OPS = (HEAP + 4096, HEAP + 8192)


def symbol(mapping, name, *, hint=None):
    """Find the one address shared by all matches for a symbol."""
    hits = {s.va for s in mapping.find(name)}
    assert len(hits) == 1, (hint, name, hits) if hint else (name, hits)
    return hits.pop()


@contextmanager
def code_hooks(uc, hooks):
    """Install (address, callback) pairs for the block and remove them even if setup fails."""
    handles = []
    try:
        for va, callback in hooks:
            # A block translated before this hook was added can skip the callback.
            if hasattr(uc, 'ctl_remove_cache'):
                uc.ctl_remove_cache(va, va + 1)
            handles.append(uc.hook_add(UC_HOOK_CODE, callback, begin=va, end=va))
        yield
    finally:
        for handle in handles:
            uc.hook_del(handle)


# These x87 control words select 24-, 53- and 64-bit significands.
X87_PRECISIONS = (0x7f, 0x27f, 0x37f)
SAVED_REGISTERS = (UC_X86_REG_EBX, UC_X86_REG_ESI, UC_X86_REG_EDI, UC_X86_REG_EBP)
GENERAL_REGISTERS = (*SAVED_REGISTERS, UC_X86_REG_EAX, UC_X86_REG_ECX, UC_X86_REG_EDX)
# Distinct register values expose swaps when a callee restores them.
SAVED_VALUES = {
    UC_X86_REG_EBX: 0x11223344, UC_X86_REG_ESI: 0x22334455,
    UC_X86_REG_EDI: 0x33445566, UC_X86_REG_EBP: 0x44556677,
}
WORLD_REGISTERS = {**SAVED_VALUES, UC_X86_REG_EAX: 0, UC_X86_REG_ECX: 0, UC_X86_REG_EDX: 0}


def prepare_call(uc, this, args, precision, *, stack_offset=0, return_address=STOP, registers=None):
    """Set up the call and return the initial ESP and the IDs of the callee-saved registers."""
    sp = STACK + 32768 + stack_offset
    uc.mem_write(sp, struct.pack('<' + 'I' * (len(args) + 1), return_address, *args))
    initial = dict.fromkeys(GENERAL_REGISTERS, 0x12345678)
    initial[UC_X86_REG_MXCSR] = 0x1f80
    if registers:
        initial.update(registers)
    if this is not None:
        initial[UC_X86_REG_ECX] = this
    for reg, value in initial.items():
        uc.reg_write(reg, value)
    uc.reg_write(UC_X86_REG_ESP, sp)
    uc.reg_write(UC_X86_REG_EFLAGS, 2)
    uc.reg_write(UC_X86_REG_FPCW, precision)
    uc.reg_write(UC_X86_REG_FPTAG, 0xffff)
    uc.reg_write(UC_X86_REG_FPSW, 0)
    return sp, list(SAVED_REGISTERS)


def run_call(uc, entry, args=(), this=None, hooks=(), precision=0x37f,
             instruction_budget=100000, expect_return=True, *, stack_offset=0,
             return_address=STOP, registers=None, cleanup=None, exception_chain=0xffffffff):
    """Run a call on the current heap and check the calling convention.

    Return the initial ESP and the IDs of the callee-saved registers.
    Member functions receive this in ECX and pop their arguments. Specify
    cleanup in bytes when checking another convention. Use stack_offset to
    vary alignment and return_address to route a float result through a stub.
    The registers mapping overrides the initial values. The exception chain
    at fs:[0] must retain its initial value. Set expect_return=False only
    for a solver loop that should exhaust the instruction budget.
    """
    if not any(lo == 0 for lo, hi, permissions in uc.mem_regions()):
        uc.mem_map(0, 4096)
    chain = struct.pack('<I', exception_chain)
    uc.mem_write(0, chain)
    sp, saved = prepare_call(uc, this, args, precision, stack_offset=stack_offset,
                             return_address=return_address, registers=registers)
    if cleanup is None:
        cleanup = 4 * len(args) if this is not None else 0
    with code_hooks(uc, hooks):
        uc.emu_start(entry, STOP, count=instruction_budget)
    if expect_return:
        assert uc.reg_read(UC_X86_REG_EIP) == STOP
        assert uc.reg_read(UC_X86_REG_ESP) == sp + 4 + cleanup
        for reg in saved:
            expected = registers.get(reg, 0x12345678) if registers else 0x12345678
            assert uc.reg_read(reg) == expected
    else:
        assert uc.reg_read(UC_X86_REG_EIP) != STOP
    assert bytes(uc.mem_read(0, 4)) == chain
    return sp, saved


def machine(img):
    """Load the image sections and map the test heap, stack and return page."""
    uc = Uc(UC_ARCH_X86, UC_MODE_32)
    lo = min((s.va for s in img.sections)) & ~4095
    hi = max((s.va + max(s.vsize, s.rsize) for s in img.sections)) + 4095 & ~4095
    uc.mem_map(lo, hi - lo)
    for s in img.sections:
        uc.mem_write(s.va, img.data[s.raw:s.raw + s.rsize])
    uc.mem_map(HEAP, 65536)
    uc.mem_map(STACK, 65536)
    uc.mem_map(STOP, 4096)
    return uc


NAMES = {
    0x31e7b0: 'physlib_solver_add_angular_correction',
    0x31e900: 'physlib_solver_add_angular_friction',
    0x31ea90: 'physlib_solver_add_linear_friction',
    0x31ec30: 'physlib_solver_add_linear_correction',
    0x31ee10: 'physlib_solver_add_linear_limits',
    0x31f000: 'physlib_solver_add_angular_limits',
    0x31f160: 'physlib_solver_constrain_local_pivots',
    0x31f3e0: 'physlib_solver_constrain_world_pivots',
    0x31f620: 'physlib_contact_build',
}


END_OPCODE = 0x400

# IEEE-754 single-precision pairs cover quiet and signaling NaNs of both
# signs, opposite infinities and signed zeros. Keep the raw payload bits.
FLOAT_PAIRS = (
    (0x7fc00001, 0x7fc54321), (0xffc54321, 0x7fc00001),
    (0x7f800001, 0xffc12345), (0xff800123, 0x7fc54321),
    (0x7fc12345, 0xffc12345), (0x7fc54321, 0x7f800002),
    (0x7f800000, 0xff800000), (0x80000000, 0),
)


def rounded_cases(precision, inputs, expected_count):
    """Yield each distinct heap once per x87 rounding mode and check the total."""
    seen = set()
    for rounding in range(4):
        # Bits 10 and 11 select the rounding mode.
        control = precision | rounding << 10
        for data, context in inputs():
            key = control, bytes(data)
            if key in seen:
                continue
            seen.add(key)
            yield data, control, (precision, rounding, *context)
    assert len(seen) == expected_count


def nonfinite_cases(precision, build):
    """Try each float pair in the scalar and vector fields returned by build.

    build takes a shared-body flag and a lane offset in bytes. It returns
    the initial heap and the address pairs to overwrite in separate copies.
    """
    def inputs():
        for shared, lane in itertools.product((False, True), range(4)):
            initial, locations = build(shared, lane * 4)
            for field, (first, second) in enumerate(locations):
                for payload in FLOAT_PAIRS:
                    data = initial.copy()
                    struct.pack_into('<I', data, first - HEAP, payload[0])
                    struct.pack_into('<I', data, second - HEAP, payload[1])
                    yield data, (shared, lane, field, payload)

    # Six scalar pairs repeat across lanes. Two vector pairs vary in all
    # four lanes, giving 4 modes * 2 body layouts * (6 + 2 * 4) * 8 payloads.
    return rounded_cases(precision, inputs, expected_count=896)


def random_rotation(rng):
    first = [rng.uniform(-1, 1) for _ in range(3)]
    norm = math.sqrt(sum(v * v for v in first))
    first = [v / norm for v in first]
    second = [rng.uniform(-1, 1) for _ in range(3)]
    projection = sum(a * b for a, b in zip(first, second))
    second = [b - projection * a for a, b in zip(first, second)]
    norm = math.sqrt(sum(v * v for v in second))
    second = [v / norm for v in second]
    third = [first[1] * second[2] - first[2] * second[1],
             first[2] * second[0] - first[0] * second[2],
             first[0] * second[1] - first[1] * second[0]]
    return [column + [0] for column in [first, second, third]]


# Heap offsets for the contact builder's 32-byte points, 28-byte properties
# and one 64-byte friction state.
CONTACT_POINTS, CONTACT_PROPERTIES, FRICTION_STATE = 12288, 12800, 13568
PROPERTY_SIZE, FRICTION_STATE_SIZE = 28, 64
# The header stores property_stride at word 5. Contact friction with and
# without spin stores result_stride at word 4.
STRIDE_WORD = {0x11801: 5, 0x51407: 4, 0x61808: 4}


def prepare_contacts(seed, rng, put, vector):
    """Populate contact points, properties and shared friction state for physlib_contact_build."""
    count = [0, 1, 2, 3, 4, 6][seed % 6]
    points, properties, state = HEAP + CONTACT_POINTS, HEAP + CONTACT_PROPERTIES, HEAP + FRICTION_STATE
    # The body pointers and substep times precede full_step_time, inverse_full_step_time,
    # coupling_scale and inverse_iteration_count.
    put(PAIR + 16, '4f', [-0.05, 0, 0.001, 0.5][seed % 4], 0, rng.uniform(0, 0.7), rng.uniform(0.1, 2))
    # Bit 2 marks a cached friction radius that must be recomputed.
    put(state, 'I', 4 if seed % 3 else 0)
    # Set tangent_bias_a (+8), tangent_bias_b (+16), angular_bias (+24), radius (+28)
    # and the two tangent vectors (+32, +48).
    for off in [8, 16, 24]:
        put(state + off, 'f', rng.uniform(-1, 1))
    put(state + 28, 'f', rng.uniform(0.1, 2))
    vector(state + 32, [0, 0, 0, 0] if seed % 2 else [0, 1, 0, 0])
    vector(state + 48, [0, 0, 0, 0])
    direction = [rng.uniform(-1, 1) for _ in range(3)]
    length = math.sqrt(sum((v * v for v in direction)))
    direction = [v / length for v in direction]
    for i in range(count):
        vector(points + 32 * i, [0, 0, 0, 1] if seed % 17 == 0 else [rng.uniform(-2, 2) for _ in range(4)])
        normal = direction[:]
        if seed % 13 == 0:
            normal = [0, 0, 0]
        elif seed % 7 == 0:
            normal = [v * (-1 if i % 2 else 1) for v in normal]
        elif seed % 5 == 0:
            normal = [rng.uniform(-1, 1) for _ in range(3)]
            length = math.sqrt(sum((v * v for v in normal)))
            normal = [v / length for v in normal]
        vector(points + 32 * i + 16, normal + [rng.uniform(-1, 1)])
        impulse = 0 if seed % 11 == 0 else rng.uniform(0.1, 3)
        friction = -0.3 if seed % 19 == 0 else rng.uniform(0.1, 1)
        put(properties + PROPERTY_SIZE * i, '6fHH', impulse, rng.uniform(-1, 1), friction,
            0, 0, rng.uniform(-1, 0.1), 1 if i > 0 and i % 2 and seed % 2 else 0, 0)
    return [points, count, properties, state, PAIR, OUTPUT]


def case(va, seed):
    """Build the same two bodies for each routine, then fill in its particular arguments."""
    rng = random.Random(seed)
    data = bytearray(65536)

    def put(address, fmt, *values):
        struct.pack_into('<' + fmt, data, address - HEAP, *values)

    def vector(address, values=None):
        put(address, '4f', *(values if values is not None else [rng.uniform(-3, 3) for _ in range(4)]))

    def prepare_body_pair():
        for j in range(2):
            body = HEAP + j * 256
            put(body + 12, 'B', seed >> j & 1)
            vector(body + 48, [rng.uniform(0.05, 2) for _ in range(4)] if seed % 11 else [0] * 4)
            vector(body + 64)
            for k, column in enumerate(random_rotation(rng)):
                vector(body + 0x50 + 16 * k, column)
        put(PAIR, 'II2f', HEAP, HEAP + 256, rng.uniform(0.1, 3), rng.uniform(0.1, 3))
        for off in range(0, 256, 16):
            vector(INPUT + off)
        put(OUTPUT, 'II', TERMS, OPS)
        data[TERMS - HEAP:TERMS - HEAP + 4096] = b'\xcd' * 4096
        data[OPS - HEAP:OPS - HEAP + 4096] = b'\xcd' * 4096

    prepare_body_pair()
    args = [INPUT, PAIR, OUTPUT]
    if va == 0x31e900:
        count = [-2, 0, 1, 2, 3, 6][seed % 6]
        axes, results = HEAP + 12288, HEAP + 12800
        put(INPUT, 'IIfl', axes, results, rng.uniform(-3, 3), count)
        for j in range(max(0, count)):
            vector(axes + j * 16)
            put(results + j * 8, '2f', rng.uniform(-3, 3), rng.uniform(-3, 3))
    if va == 0x31ea90:
        put(INPUT + 36, 'I', HEAP + 3072)
        put(HEAP + 3072, '2f', rng.uniform(-3, 3), rng.uniform(-3, 3))
    if va == 0x31f160:
        for j in range(2):
            transform = HEAP + 2048 + j * 256
            for k, column in enumerate(random_rotation(rng)):
                vector(transform + 16 * k, column)
            vector(transform + 48, [rng.uniform(-3, 3) for _ in range(3)] + [1])
        args = [HEAP + 2048, HEAP + 2304, INPUT, INPUT + 16, PAIR, OUTPUT]
    if va == 0x31f3e0:
        args = [INPUT, INPUT + 16, PAIR, OUTPUT]
    if va == 0x31f620:
        args = prepare_contacts(seed, rng, put, vector)
    return data, args


def execute(uc, entry, data, args, precision):
    uc.mem_write(HEAP, bytes(data))
    # Start the builders with all general-purpose registers clear except ESP.
    cleared = dict.fromkeys(GENERAL_REGISTERS, 0)
    run_call(uc, entry, args, precision=precision, registers=cleared)
    return bytes(uc.mem_read(HEAP, len(data)))


@pytest.fixture(scope='module')
def solver_images():
    retail_path = retail_xbe_path()
    if not Path(retail_path).exists():
        pytest.skip('retail XBE not present')
    image_path = Path(os.environ.get('HALO2_SOLVER_TEST_IMAGE', str(Path(ROOT) / 'build/halo2.exe')))
    if not image_path.exists() or not image_path.with_suffix('.map').exists():
        pytest.skip('run the full checker to build the solver test image')
    return (machine(Xbe(retail_path)), machine(Pe(image_path)),
            LinkMap.read(image_path.with_suffix('.map')))


@pytest.mark.parametrize('retail_va,name', NAMES.items(), ids=lambda value: hex(value) if isinstance(value, int) else value)
@pytest.mark.parametrize('precision', X87_PRECISIONS)
def test_solver_outputs_agree_with_retail(solver_images, retail_va, name, precision):
    retail_machine, compiled_machine, symbols = solver_images
    entry = symbol(symbols, name, hint='rebuild the image with the solver sources')
    for seed in range(64):
        data, args = case(retail_va, seed)
        retail = execute(retail_machine, retail_va, data, args, precision)
        compiled = execute(compiled_machine, entry, data, args, precision)
        retail_cursors = struct.unpack_from('<II', retail, OUTPUT - HEAP)
        compiled_cursors = struct.unpack_from('<II', compiled, OUTPUT - HEAP)
        assert retail_cursors == compiled_cursors, (
            hex(retail_va), seed, precision, 'cursors', retail_cursors, compiled_cursors)
        assert TERMS <= retail_cursors[0] <= TERMS + 4096
        assert OPS <= retail_cursors[1] <= OPS + 4096
        terms = slice(TERMS - HEAP, retail_cursors[0] - HEAP)
        operations = slice(OPS - HEAP, retail_cursors[1] - HEAP)
        retail_bytes = retail[terms] + retail[operations]
        compiled_bytes = compiled[terms] + compiled[operations]
        if retail_va != 0x31f620:
            assert retail_bytes == compiled_bytes, (hex(retail_va), seed, precision)
        else:
            # Only the updated distance (+20 through +23) in each property
            # can differ. Check it with the other floats below.
            count = args[1]
            flags = slice(FRICTION_STATE, FRICTION_STATE + 4)
            assert retail[flags] == compiled[flags]
            for i in range(count):
                start = CONTACT_PROPERTIES + PROPERTY_SIZE * i
                assert retail[start:start + 20] == compiled[start:start + 20]
                assert retail[start + 24:start + PROPERTY_SIZE] == compiled[start + 24:start + PROPERTY_SIZE]
            properties = slice(CONTACT_PROPERTIES, CONTACT_PROPERTIES + PROPERTY_SIZE * count)
            state = slice(FRICTION_STATE, FRICTION_STATE + FRICTION_STATE_SIZE)
            retail_bytes += retail[properties] + retail[state]
            compiled_bytes += compiled[properties] + compiled[state]
            for offset in range(0, len(retail_bytes), 4):
                if retail_bytes[offset:offset + 4] == compiled_bytes[offset:offset + 4]:
                    continue
                retail_float = struct.unpack_from('<f', retail_bytes, offset)[0]
                compiled_float = struct.unpack_from('<f', compiled_bytes, offset)[0]
                assert math.isclose(retail_float, compiled_float, rel_tol=3e-06, abs_tol=3e-06), (
                    seed, precision, offset, retail_float, compiled_float)
        cursor = OPS - HEAP
        while cursor < retail_cursors[1] - HEAP:
            opcode = struct.unpack_from('<I', retail, cursor)[0]
            assert struct.unpack_from('<I', compiled, cursor)[0] == opcode
            size = opcode >> 8 & 255
            assert size >= 4 and cursor + size <= retail_cursors[1] - HEAP
            # Pointers and integer strides must match bit for bit.
            for word in range(1, size // 4):
                at = cursor + 4 * word
                value = struct.unpack_from('<I', retail, at)[0]
                if HEAP <= value < HEAP + 65536 or word == STRIDE_WORD.get(opcode):
                    assert retail[at:at + 4] == compiled[at:at + 4]
            cursor += size
        for start, end in [(terms.stop, TERMS - HEAP + 4096), (operations.stop, OPS - HEAP + 4096)]:
            assert retail[start:end] == compiled[start:end] == data[start:end]
