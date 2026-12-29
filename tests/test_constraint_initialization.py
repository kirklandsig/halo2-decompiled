"""Compare motion deactivator construction, prismatic joint description
construction and field import with retail.

On Windows run pytest -p no:faulthandler tests/test_constraint_initialization.py
with Unicorn, the retail XBE and a full checker build. test_solver_rows supplies
the images. test_motion_reference also uses the construction helpers here.
"""
import random
import struct

import pytest

pytest.importorskip('unicorn')
from unicorn import UC_HOOK_CODE
from unicorn.x86_const import (
    UC_X86_REG_EAX, UC_X86_REG_EBX, UC_X86_REG_ECX, UC_X86_REG_EDX,
    UC_X86_REG_ESI, UC_X86_REG_EDI, UC_X86_REG_EBP, UC_X86_REG_ESP,
    UC_X86_REG_EIP, UC_X86_REG_EFLAGS, UC_X86_REG_FPCW, UC_X86_REG_FPTAG,
    UC_X86_REG_FPSW, UC_X86_REG_MXCSR,
)
from test_solver_rows import HEAP, STACK, STOP, solver_images  # noqa: F401

OBJECT, SOURCE, SHAPE, TABLE = (HEAP + 256, HEAP + 1024, HEAP + 1536, HEAP + 2048)
CALLBACK = STOP + 128
CASES = {
    'entity': (0x314710, '??0c_physlib_motion_deactivator@@QAE@PAVc_physlib_entity_view@@@Z'),
    'serialized': (0x3147c0, '??0c_physlib_motion_deactivator@@QAE@PBUs_physlib_deactivation_settings@@@Z'),
    'description': (0x314bb0, '??0s_physlib_prismatic_description@@QAE@XZ'),
    'import': (0x314cd0, '?import_fields@c_physlib_prismatic@@'),
}


def symbol_address(symbols, prefix):
    """Return the unique address whose decorated symbol name starts with prefix.
    The parameter codes distinguish the two motion deactivator constructors.
    """
    hits = {s.va for s in symbols.symbols if s.name.startswith(prefix)}
    assert len(hits) == 1, ('rebuild the full image', prefix, hits)
    return hits.pop()


def execute(uc, entry, kind, seed):
    """Run one CASES entry with inputs selected by seed. Return the heap
    bytes prepared for comparison and the arguments or object state recorded
    by the callback. The constructed object remains in emulated memory.
    """
    # The /GX constructor links its exception frame through fs:[0]. Unicorn's
    # flat segment base is zero; provide the thread's initial chain terminator.
    if not any(lo == 0 for lo, hi, permissions in uc.mem_regions()):
        uc.mem_map(0, 4096)
    uc.mem_write(0, struct.pack('<I', 0xffffffff))
    rng = random.Random(seed)
    data = bytearray(rng.getrandbits(8) for _ in range(4096))
    # The largest source record is the 160-byte prismatic joint description.
    for offset in range(0, 160, 4):
        struct.pack_into('<f', data, SOURCE - HEAP + offset, rng.uniform(-20, 20))
    struct.pack_into('<I', data, SHAPE - HEAP, TABLE)
    # The shape calls bounds through slot 6 (+0x18). The joint calls valid
    # through slot 7 (+0x1c) after copying the description's fields.
    struct.pack_into('<I', data, TABLE - HEAP + 0x18, CALLBACK)
    struct.pack_into('<I', data, TABLE - HEAP + 0x1c, CALLBACK)
    if kind == 'entity':
        struct.pack_into('<I', data, SOURCE - HEAP + 12, SHAPE if seed % 2 else 0)
    if kind == 'import':
        struct.pack_into('<I', data, OBJECT - HEAP, TABLE)
    uc.mem_write(HEAP, bytes(data))
    observed = []

    def callback(machine, address, size, user):
        sp = machine.reg_read(UC_X86_REG_ESP)
        ret = struct.unpack('<I', machine.mem_read(sp, 4))[0]
        this = machine.reg_read(UC_X86_REG_ECX)
        if kind == 'entity':
            transform, tolerance, output = struct.unpack('<III', machine.mem_read(sp + 4, 12))
            observed.append((this, tolerance, bytes(machine.mem_read(transform, 64))))
            # Include degenerate boxes and a nonzero fourth lane, which must
            # not contribute to the squared radius.
            low = [-seed, seed / 4, -2, 100]
            high = low if seed % 5 == 0 else [seed / 2, seed + 1, 7, 200]
            machine.mem_write(output, struct.pack('<8f', *(low + high)))
            consumed = 12
        else:
            assert kind == 'import'
            # valid returns a one-byte result in caller-provided storage.
            # Capture the joint at validation time, then alternate success and failure.
            result = struct.unpack('<I', machine.mem_read(sp + 4, 4))[0]
            observed.append((this, bytes(machine.mem_read(OBJECT, 0xe0))))
            machine.mem_write(result, bytes([seed % 2]))
            machine.reg_write(UC_X86_REG_EAX, result)
            consumed = 4
        machine.reg_write(UC_X86_REG_ESP, sp + 4 + consumed)
        machine.reg_write(UC_X86_REG_EIP, ret)

    hook = uc.hook_add(UC_HOOK_CODE, callback, begin=CALLBACK, end=CALLBACK)
    args = [] if kind == 'description' else [SOURCE]
    sp = STACK + 32768
    uc.mem_write(sp, struct.pack('<' + 'I' * (len(args) + 1), STOP, *args))
    saved = [UC_X86_REG_EBX, UC_X86_REG_ESI, UC_X86_REG_EDI, UC_X86_REG_EBP]
    for reg in saved + [UC_X86_REG_EAX, UC_X86_REG_EDX]:
        uc.reg_write(reg, 0x12345678)
    uc.reg_write(UC_X86_REG_ECX, OBJECT)
    uc.reg_write(UC_X86_REG_ESP, sp)
    uc.reg_write(UC_X86_REG_EFLAGS, 2)
    uc.reg_write(UC_X86_REG_FPCW, 0x37f)
    uc.reg_write(UC_X86_REG_FPTAG, 0xffff)
    uc.reg_write(UC_X86_REG_FPSW, 0)
    uc.reg_write(UC_X86_REG_MXCSR, 0x1f80)
    try:
        uc.emu_start(entry, STOP, count=10000)
    finally:
        uc.hook_del(hook)
    assert uc.reg_read(UC_X86_REG_EIP) == STOP
    assert bytes(uc.mem_read(0, 4)) == b'\xff' * 4
    assert uc.reg_read(UC_X86_REG_ESP) == sp + 4 * (len(args) + 1)
    assert all(uc.reg_read(reg) == 0x12345678 for reg in saved)
    if kind != 'import':
        assert uc.reg_read(UC_X86_REG_EAX) == OBJECT
    assert len(observed) == (seed % 2 if kind == 'entity' else int(kind == 'import'))
    output = bytearray(uc.mem_read(HEAP, len(data)))
    if kind != 'import':
        # Ignore the first word of each constructor's output in the heap comparison.
        # The motion deactivator's vtable is checked separately after the seed loop.
        # In the prismatic description this word is the first body pointer.
        output[OBJECT - HEAP:OBJECT - HEAP + 4] = b'\0' * 4
    return bytes(output), observed


@pytest.mark.parametrize('kind', CASES)
def test_constraint_initialization_agrees_with_retail(solver_images, kind):
    retail, compiled, symbols = solver_images
    retail_va, prefix = CASES[kind]
    compiled_va = symbol_address(symbols, prefix)
    for seed in range(32):
        expected = execute(retail, retail_va, kind, seed)
        actual = execute(compiled, compiled_va, kind, seed)
        assert actual == expected, (kind, seed)
    if kind in ('entity', 'serialized'):
        table = struct.unpack('<I', compiled.mem_read(OBJECT, 4))[0]
        assert table == symbol_address(symbols, '??_7c_physlib_motion_deactivator@@6B@')
        assert struct.unpack('<I', retail.mem_read(OBJECT, 4))[0] == 0x414abc
        for slot, name in [(3, 'c_physlib_motion_deactivator::get_type_descriptor'), (5, 'c_physlib_motion_deactivator::physlib_body_can_sleep_strict'),
                           (6, 'c_physlib_motion_deactivator::physlib_body_can_sleep_relaxed'), (7, 'c_physlib_motion_deactivator::kind')]:
            target = struct.unpack('<I', compiled.mem_read(table + 4 * slot, 4))[0]
            assert target in {s.va for s in symbols.find(name)}, (slot, name)
