"""Check motion deactivator thresholds and the settings imported by a sliding joint.

Start at test_motion_deactivator_construction for the two ways to set a body's
rest thresholds. test_motion_reference reuses CASES and execute. The prismatic
tests below check the description defaults and the fields copied into a joint.

Run pytest tests/test_constraint_initialization.py with Unicorn, the retail XBE
and a full checker build. Add -p no:faulthandler on Windows.
"""
import random
import struct

import pytest

pytest.importorskip('unicorn')
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_ECX, UC_X86_REG_ESP
from test_constraint_families import member as symbol_address, put, words, return_from_hook
from test_solver_rows import HEAP, STOP, run_call, solver_images  # noqa: F401

OBJECT, SOURCE, SHAPE, TABLE = HEAP + 256, HEAP + 1024, HEAP + 1536, HEAP + 2048
CALLBACK = STOP + 128


def initial_fields(seed):
    """Fill the heap and the 160-byte source area with reproducible test values."""
    rng = random.Random(seed)
    data = bytearray(rng.getrandbits(8) for _ in range(4096))
    for offset in range(0, 160, 4):
        put(data, SOURCE + offset, 'f', rng.uniform(-20, 20))
    put(data, SHAPE, 'I', TABLE)
    # The shape calls bounds through slot 6. The joint calls valid through slot 7.
    put(data, TABLE + 0x18, 'II', CALLBACK, CALLBACK)
    return data


# The parameter codes distinguish the two constructors in the linker map.
CASES = {
    'entity': (0x314710, '??0c_physlib_motion_deactivator@@QAE@PAVc_physlib_entity_view@@@Z'),
    'serialized': (0x3147c0, '??0c_physlib_motion_deactivator@@QAE@PBUs_physlib_deactivation_settings@@@Z'),
}


def execute(uc, entry, kind, seed):
    """Construct a motion deactivator and return the heap snapshot and bounds queries.

    Leave the constructed object in memory for the lifetime tests.
    """
    data = initial_fields(seed)
    if kind == 'entity':
        # The entity's collision shape pointer sits at +12.
        put(data, SOURCE + 12, 'I', SHAPE if seed % 2 else 0)
    observed = []

    def bounds(machine, address, size, user):
        assert kind == 'entity'
        sp = machine.reg_read(UC_X86_REG_ESP)
        transform, tolerance, output = words(machine, sp + 4, 3)
        observed.append((machine.reg_read(UC_X86_REG_ECX), tolerance, bytes(machine.mem_read(transform, 64))))
        # Include degenerate boxes and a nonzero fourth lane, which must
        # not contribute to the squared radius.
        low = [-seed, seed / 4, -2, 100]
        high = low if seed % 5 == 0 else [seed / 2, seed + 1, 7, 200]
        machine.mem_write(output, struct.pack('<8f', *(low + high)))
        return_from_hook(machine, 12)

    uc.mem_write(HEAP, bytes(data))
    run_call(uc, entry, [SOURCE], OBJECT, [(CALLBACK, bounds)], instruction_budget=10000)
    assert uc.reg_read(UC_X86_REG_EAX) == OBJECT
    assert len(observed) == (seed % 2 if kind == 'entity' else 0)
    output = bytearray(uc.mem_read(HEAP, len(data)))
    # Compare the vtable separately after the seed loop.
    put(output, OBJECT, 'I', 0)
    return bytes(output), observed


@pytest.mark.parametrize('kind', CASES)
def test_motion_deactivator_construction(solver_images, kind):
    retail, compiled, symbols = solver_images
    retail_va, prefix = CASES[kind]
    compiled_va = symbol_address(symbols, prefix)
    for seed in range(32):
        expected = execute(retail, retail_va, kind, seed)
        actual = execute(compiled, compiled_va, kind, seed)
        assert actual == expected, (kind, seed)
    table, = words(compiled, OBJECT)
    assert table == symbol_address(symbols, '??_7c_physlib_motion_deactivator@@6B@')
    assert words(retail, OBJECT) == (0x414abc,)
    for slot, name in [(3, 'c_physlib_motion_deactivator::get_type_descriptor'),
                       (5, 'c_physlib_motion_deactivator::physlib_body_can_sleep_strict'),
                       (6, 'c_physlib_motion_deactivator::physlib_body_can_sleep_relaxed'),
                       (7, 'c_physlib_motion_deactivator::kind')]:
        target, = words(compiled, table + 4 * slot)
        assert target in {s.va for s in symbols.find(name)}, (slot, name)


def prismatic_fields(uc, entry, kind, seed):
    """Construct the description or import it and capture the joint at validation."""
    data = initial_fields(seed)
    if kind == 'import':
        put(data, OBJECT, 'I', TABLE)
    observed = []

    def valid(machine, address, size, user):
        assert kind == 'import'
        result, = words(machine, machine.reg_read(UC_X86_REG_ESP) + 4)
        # The 0xe0-byte snapshot covers the joint's imported fields before valid returns.
        observed.append((machine.reg_read(UC_X86_REG_ECX), bytes(machine.mem_read(OBJECT, 0xe0))))
        # Alternate success and failure in the caller's one-byte result buffer.
        machine.mem_write(result, bytes([seed % 2]))
        machine.reg_write(UC_X86_REG_EAX, result)
        return_from_hook(machine, 4)

    uc.mem_write(HEAP, bytes(data))
    args = [] if kind == 'description' else [SOURCE]
    run_call(uc, entry, args, OBJECT, [(CALLBACK, valid)], instruction_budget=10000)
    assert len(observed) == int(kind == 'import')
    output = bytearray(uc.mem_read(HEAP, len(data)))
    if kind == 'description':
        assert uc.reg_read(UC_X86_REG_EAX) == OBJECT
        # Exclude the description's first body pointer from the comparison.
        put(output, OBJECT, 'I', 0)
    return bytes(output), observed


@pytest.mark.parametrize('kind,retail_va,prefix', [
    ('description', 0x314bb0, '??0s_physlib_prismatic_description@@QAE@XZ'),
    ('import', 0x314cd0, '?import_fields@c_physlib_prismatic@@'),
])
def test_prismatic_initialization_agrees_with_retail(solver_images, kind, retail_va, prefix):
    retail, compiled, symbols = solver_images
    compiled_va = symbol_address(symbols, prefix)
    for seed in range(32):
        expected = prismatic_fields(retail, retail_va, kind, seed)
        actual = prismatic_fields(compiled, compiled_va, kind, seed)
        assert actual == expected, (kind, seed)
