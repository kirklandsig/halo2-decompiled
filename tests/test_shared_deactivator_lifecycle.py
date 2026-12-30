"""Compare the lifetime of c_physlib_shared_deactivator with retail.

Unicorn runs the constructor or factory and the destructor or deleting
destructor in both images from solver_images. Hooks simulate allocation,
release and removal from the name registry. The reference destructor runs
in each image.
"""
import random
import struct

import pytest

pytest.importorskip('unicorn')
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_ECX, UC_X86_REG_ESP
from test_solver_rows import HEAP, STACK, STOP, solver_images  # noqa: F401
from test_constraint_families import address, call_with_distinct_registers, put, words, return_from_hook
from test_contact_lifecycle import clobber

OBJECT, ALLOCATOR, TABLE = HEAP + 0x100, HEAP + 0x200, HEAP + 0x300
ALLOCATE, RELEASE = STOP + 0x100, STOP + 0x110
ALLOCATE_BLOCK, RELEASE_BLOCK = 4 * 4, 5 * 4
REFERENCE_COUNT = 6
RETAIL_TABLE, RETAIL_BASE_TABLE = 0x415100, 0x452c30


def run(uc, entries, seed, factory, deleting):
    """Run one lifetime and return both heap snapshots and the callback log.

    Replace each snapshot's vtable pointer with its retail address so the heaps
    compare byte for byte.
    """
    data = bytearray(random.Random(seed).randbytes(65536))
    put(data, ALLOCATOR, 'I', TABLE)
    put(data, TABLE + ALLOCATE_BLOCK, 'I', ALLOCATE)
    put(data, TABLE + RELEASE_BLOCK, 'I', RELEASE)
    uc.mem_write(HEAP, bytes(data))
    uc.mem_write(entries['allocator'], struct.pack('<I', ALLOCATOR))
    events = []

    def hook(machine, pc, size, user):
        """Simulate the allocator and set_name(NULL).

        The deactivator occupies eight bytes and uses allocation tag 0x26.
        """
        sp = machine.reg_read(UC_X86_REG_ESP)
        receiver = machine.reg_read(UC_X86_REG_ECX)
        result = 0
        if pc == ALLOCATE:
            assert receiver == ALLOCATOR and words(machine, sp + 4, 2) == (8, 0x26)
            events.append(('allocate', 8, 0x26))
            pop = 8
            result = OBJECT
        elif pc == RELEASE:
            assert receiver == ALLOCATOR
            obj, length, tag = words(machine, sp + 4, 3)
            assert obj == OBJECT and tag == 0x26
            assert length == struct.unpack('<H', machine.mem_read(OBJECT + 4, 2))[0]
            events.append(('release', length, tag))
            pop = 12
        else:
            assert pc == entries['unregister'] and receiver == OBJECT
            assert words(machine, sp + 4) == (0,)
            flags, = struct.unpack('<H', machine.mem_read(OBJECT + 4, 2))
            assert not flags & 0x8000
            events.append(('unregister', flags))
            pop = 4
        machine.reg_write(UC_X86_REG_EAX, result)
        clobber(machine)
        return_from_hook(machine, pop)

    def invoke(target, args=(), receiver=OBJECT):
        hooks = [(ALLOCATE, hook), (RELEASE, hook), (entries['unregister'], hook)]
        uc.mem_write(STACK, b'\xa7' * 65536)
        call_with_distinct_registers(uc, target, args, receiver, range(0x123400, 0x123404), hooks)
        return uc.reg_read(UC_X86_REG_EAX)

    result = invoke(entries['factory'], receiver=None) if factory else invoke(entries['constructor'])
    assert result == OBJECT and words(uc, OBJECT) == (entries['table'],)
    assert struct.unpack('<H', uc.mem_read(OBJECT + REFERENCE_COUNT, 2))[0] == 1
    constructed = bytearray(uc.mem_read(HEAP, 65536))
    put(constructed, OBJECT, 'I', RETAIL_TABLE)

    # Bit 15 marks a registered name. The low 15 bits give the block size.
    flags = [0, 8, 0x123, 0x7fff][seed // 2 % 4] | (0x8000 if seed & 1 else 0)
    count = [0, 1, 2, 0xffff][seed // 8 % 4]
    uc.mem_write(OBJECT + 4, struct.pack('<2H', flags, count))
    delete_flags = [0, 1, 2, 3, 0xffffffff, 0x80000000][seed // 16 % 6]
    if deleting:
        # Vtable slot zero destroys the object. Bit zero also requests release of its storage.
        entry, = words(uc, entries['table'])
        assert entry == entries['deleting']
        assert invoke(entry, [delete_flags]) == OBJECT
    else:
        invoke(entries['destructor'])
    assert words(uc, OBJECT) == (entries['base_table'],)
    assert struct.unpack('<2H', uc.mem_read(OBJECT + 4, 4)) == (flags & 0x7fff, count)
    expected = []
    if factory:
        expected.append(('allocate', 8, 0x26))
    if flags & 0x8000:
        expected.append(('unregister', flags & 0x7fff))
    if deleting and delete_flags & 1:
        expected.append(('release', flags & 0x7fff, 0x26))
    assert events == expected
    destroyed = bytearray(uc.mem_read(HEAP, 65536))
    put(destroyed, OBJECT, 'I', RETAIL_BASE_TABLE)
    return constructed, destroyed, events


@pytest.mark.parametrize('factory', [False, True], ids=['constructor', 'factory'])
@pytest.mark.parametrize('deleting', [False, True], ids=['destructor', 'delete'])
def test_shared_deactivator_lifetime_matches_retail(solver_images, factory, deleting):
    retail, compiled, symbols = solver_images
    retail_entries = dict(
        constructor=0x3192c0, factory=0x31c4f0, destructor=0x3192b0,
        deleting=0x3192d0, allocator=0x480118, unregister=0x2d7240,
        table=RETAIL_TABLE, base_table=RETAIL_BASE_TABLE)

    def table(name):
        """Look up the MSVC-decorated vtable symbol for a plain class name."""
        hits = {s.va for s in symbols.symbols if s.name == '??_7' + name + '@@6B@'}
        assert len(hits) == 1
        return hits.pop()

    compiled_entries = dict(
        constructor=address(symbols, 'c_physlib_shared_deactivator::c_physlib_shared_deactivator'),
        factory=address(symbols, 'physlib_deactivator_create_no_sleep'),
        destructor=address(symbols, 'c_physlib_typed_reference_base::~c_physlib_typed_reference_base'),
        deleting=address(symbols, "c_physlib_shared_deactivator::`deleting destructor'"),
        allocator=address(symbols, 'g_physlib_memory_allocator'),
        unregister=address(symbols, 'c_physlib_object_base::set_name'),
        table=table('c_physlib_shared_deactivator'), base_table=table('c_sized_reference'))
    for seed in range(96):
        expected = run(retail, retail_entries, seed, factory, deleting)
        actual = run(compiled, compiled_entries, seed, factory, deleting)
        assert actual == expected, (seed, factory, deleting)
