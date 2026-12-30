"""Compare c_physlib_motion_force_view::add_force_at and interpolate_sweep with the retail XBE.

These optional Unicorn checks require a retail XBE and a current full build.
The fixture relocates both compiled callers into the retail image so
interpolate_sweep calls the four retail math callees. This tests caller
reconstruction and leaves those compiled callees, including the
quaternion-to-matrix implementation at 0x372500, untested here.
"""
import math
import random
import struct
from pathlib import Path

import pytest

pytest.importorskip("unicorn", reason="optional x86 differential checks")
from capstone import Cs, CS_ARCH_X86, CS_MODE_32
from capstone.x86 import X86_OP_IMM, X86_OP_MEM

from linkmap import LinkMap
from pe import Pe
from xbe import Xbe
from test_solver_rows import HEAP, STACK, machine as make_machine
from test_constraint_families import call_with_distinct_registers

ROOT = Path(__file__).resolve().parents[1]
RETAIL_XYZ_MASK_VA = 0x415120  # g_physlib_motion_xyz_mask clears the fourth lane.
SWEEP_RADIUS, ROTATION = 0xc, 0x30
SWEEP_CENTERS, SWEEP_FRACTION, TRANSFORM = 0x60, 0x7c, 0x80
SAVED_LINEAR, SAVED_ANGULAR = 0xc0, 0xd0
FORCE_OFFSET, TORQUE_OFFSET = 0xf0, 0x100
VECTOR_SIZE = 16
FOURTH_LANE = 12

CALLERS, MASK = 0x40000000, 0x40003000
OBJECT, FORCE, POINT = HEAP + 0x1000, HEAP + 0x2000, HEAP + 0x2010
FUNCTIONS = {
    0x31acd0: ("c_physlib_motion_force_view::add_force_at", 115),
    0x31b700: ("c_physlib_motion_force_view::interpolate_sweep", 587),
}
CALLEES = [0x319300, 0x1d8d60, 0x372500, 0x2db7a0] * 2
CALLEE_NAMES = {
    0x319300: "c_physlib_rotation_quaternion::physlib_quaternion_multiply",
    0x1d8d60: "s_physlib_rotation_quaternion::physlib_quaternion_normalize",
    0x372500: "s_physlib_motion_rotation_matrix::physlib_rotation_from_quaternion",
    0x2db7a0: "s_physlib_quaternion_rotated_vector::physlib_quaternion_rotate_vector",
}


@pytest.fixture(scope="module")
def images():
    from xbe import retail_xbe_path
    path = Path(retail_xbe_path())
    if not path.exists() or not (ROOT / "build/halo2.exe").exists():
        pytest.skip("retail XBE and full compiled image are required")
    retail = Xbe(path)
    compiled = Pe(ROOT / "build/halo2.exe")
    mapping = LinkMap.read(ROOT / "build/halo2.map")
    entries = {}
    for va, (name, _) in FUNCTIONS.items():
        hits = mapping.find(name)
        if len(hits) != 1:
            pytest.skip("full build does not contain this motion batch")
        entries[va] = hits[0].va
    machine = make_machine(retail)
    machine.mem_map(CALLERS, 0x10000)
    mask = retail.read(RETAIL_XYZ_MASK_VA, VECTOR_SIZE)
    machine.mem_write(MASK, mask)

    decoder = Cs(CS_ARCH_X86, CS_MODE_32)
    decoder.detail = True
    # Relocate only these compiled callers, keeping retail globals intact.
    # Check every relocated reference against the actual linker targets/data.
    relocated = {}
    for index, (va, entry) in enumerate(entries.items()):
        size = FUNCTIONS[va][1]
        code = bytearray(compiled.read(entry, size))
        destination = CALLERS + index * 0x1000
        instructions = list(decoder.disasm(bytes(code), entry))
        assert instructions[-1].mnemonic == "ret"
        assert instructions[-1].address + instructions[-1].size == entry + size
        calls = [i for i in instructions if i.mnemonic == "call"]
        assert len(calls) == (len(CALLEES) if va == 0x31b700 else 0)
        for instruction, target in zip(calls, CALLEES):
            assert instruction.size == 5 and instruction.operands[0].type == X86_OP_IMM
            candidates = mapping.find(CALLEE_NAMES[target])
            assert instruction.operands[0].imm in {s.va for s in candidates}
            offset = instruction.address - entry
            struct.pack_into("<i", code, offset + 1, target - destination - offset - 5)
        for instruction in instructions:
            if instruction.mnemonic.startswith("j"):
                assert entry <= instruction.operands[0].imm < entry + size
            for operand in instruction.operands:
                if operand.type == X86_OP_MEM and not operand.mem.base and not operand.mem.index:
                    assert compiled.read(operand.mem.disp, 16) == mask
                    assert instruction.disp_size == 4
                    struct.pack_into("<I", code,
                                     instruction.address - entry + instruction.disp_offset, MASK)
        machine.mem_write(destination, bytes(code))
        relocated[va] = destination
    return machine, relocated


def _case(seed):
    rng = random.Random(seed)
    memory = bytearray(b"\xcd" * 0x10000)

    def put(offset, fmt, *values):
        struct.pack_into("<" + fmt, memory, OBJECT - HEAP + offset, *values)

    for offset in range(0x20, TORQUE_OFFSET + VECTOR_SIZE, VECTOR_SIZE):
        put(offset, "4f", *(rng.uniform(-4, 4) for _ in range(4)))
    put(SWEEP_RADIUS, "f", [0.0, 0.1, 1.0, 10.0][seed % 4])
    quaternion = [rng.uniform(-1, 1) for _ in range(4)]
    length = math.sqrt(sum(x*x for x in quaternion))
    put(ROTATION, "4f", *(x/length for x in quaternion))
    if seed % 11 == 0:
        put(SAVED_ANGULAR, "4f", 0.0, 0.0, 0.0, 0.0)
    if seed % 7 == 0:
        put(SAVED_LINEAR, "4f", 0.0, 0.0, 0.0, 0.0)
    put(SAVED_LINEAR + FOURTH_LANE, "f", 0.0)
    put(SAVED_ANGULAR + FOURTH_LANE, "f", 0.0)
    previous = [0.0, 1.0, 0.5, -0.25, 1.25, rng.random()][seed % 6]
    put(SWEEP_FRACTION, "f", previous)
    struct.pack_into("<4f", memory, FORCE - HEAP,
                     rng.uniform(-5, 5), rng.uniform(-5, 5), rng.uniform(-5, 5), 0.0)
    struct.pack_into("<4f", memory, POINT - HEAP,
                     rng.uniform(-5, 5), rng.uniform(-5, 5), rng.uniform(-5, 5), 1.0)
    fraction = [0.0, 1.0, previous, 0.25, 1.5, -0.5][seed % 6]
    duration = [0.0, 1/60, 1/30, -1/60, rng.uniform(0.001, 0.5)][seed % 5]
    return memory, fraction, duration


def _execute(machine, entry, memory, args, precision):
    machine.mem_write(HEAP, bytes(memory))
    machine.mem_write(STACK, b"\xcc" * 0x10000)
    saved = (0x12345678, 0x23456789, 0x3456789a, 0x456789ab)
    call_with_distinct_registers(machine, entry, args, OBJECT, saved,
                                 precision=precision, instruction_budget=20000)
    return bytes(machine.mem_read(HEAP, len(memory)))


@pytest.mark.parametrize("va", FUNCTIONS)
@pytest.mark.parametrize("precision", [0x7f, 0x27f, 0x37f])
def test_motion_against_retail(images, va, precision):
    machine, entries = images
    for seed in range(128):
        memory, fraction, duration = _case(seed)
        if va == 0x31acd0:
            args = (FORCE, POINT)
            changed = range(FORCE_OFFSET, TORQUE_OFFSET + VECTOR_SIZE)
        else:
            args = struct.unpack("<II", struct.pack("<ff", fraction, duration))
            changed = set(range(ROTATION, ROTATION + VECTOR_SIZE))
            changed.update(range(SWEEP_CENTERS, TRANSFORM))
            changed.update(range(TRANSFORM, SAVED_LINEAR))
        expected = _execute(machine, va, memory, args, precision)
        actual = _execute(machine, entries[va], memory, args, precision)
        assert expected == actual, (hex(va), precision, seed)
        allowed = {OBJECT - HEAP + offset for offset in changed}
        assert all(a == b or i in allowed for i, (a, b) in enumerate(zip(memory, actual)))
