"""Check how the contact constraint's add and remove methods grow storage and reuse
IDs for collision points.

Pytest supplies both images through the solver_images fixture from
test_solver_rows. Unicorn runs the storage routines. Hooks record block
allocation, release and changes to the owner's solver space.
"""
import random
import struct

import pytest
pytest.importorskip('unicorn')
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_ECX, UC_X86_REG_ESP
from test_solver_rows import HEAP, STOP, solver_images  # noqa: F401
from test_constraint_families import ARRAY_BLOCK_TAG, address, put, words, execute, return_from_hook
from test_contact_lifecycle import normalize_table, clobber

OBJECT, OWNER, ALLOCATOR = HEAP + 0x1000, HEAP + 0x3000, HEAP + 0x4000
OWNER_TABLE, MEMORY_TABLE, OUTPUT = HEAP + 0x5000, HEAP + 0x5100, HEAP + 0x6000
ALLOCATE, RELEASE, ADD, REMOVE = STOP + 0x100, STOP + 0x110, STOP + 0x120, STOP + 0x130
CONSTRUCT = 0x31c000
ADD_POINT = 0x31be80
REMOVE_POINT = 0x31bc90
DESTROY = 0x315510
NAMES = {
    CONSTRUCT: 'c_physlib_default_contact_constraint::c_physlib_default_contact_constraint',
    ADD_POINT: 's_physlib_contact_constraint_prefix::add',
    REMOVE_POINT: 's_physlib_contact_constraint_prefix::remove',
    DESTROY: 'c_physlib_contact_constraint::~c_physlib_contact_constraint',
}
PROPERTIES_SIZE_OFFSET = 0x94
SIZE_AND_FLAGS_OFFSET = 4
CONTACT_CONSTRAINT_SIZE = 0x110


def contact_memory_hooks(calls, expected_allocator=None):
    """Return allocation and release hooks that log each block in calls.

    Allocations leave a gap between blocks. If supplied, expected_allocator
    identifies the receiver to check in ECX on each allocation.
    """
    cursor = HEAP + 0x9000

    def allocate(machine, va, size, user):
        nonlocal cursor
        length, tag = words(machine, machine.reg_read(UC_X86_REG_ESP) + 4, 2)
        assert tag == ARRAY_BLOCK_TAG
        if expected_allocator is not None:
            assert machine.reg_read(UC_X86_REG_ECX) == expected_allocator
        block = cursor
        cursor += (length + 31) & ~15
        assert cursor < HEAP + 65536
        calls.append(('allocate', block, length, tag))
        machine.reg_write(UC_X86_REG_EAX, block)
        clobber(machine)
        return_from_hook(machine, 8)

    def release(machine, va, size, user):
        calls.append(('release', *words(machine, machine.reg_read(UC_X86_REG_ESP) + 4, 3)))
        clobber(machine)
        return_from_hook(machine, 12)

    return [(ALLOCATE, allocate), (RELEASE, release)]


def exercise_storage(uc, original, symbols, data, seed, count):
    uc.mem_write(0x480118 if original else address(symbols, 'g_physlib_memory_allocator'), struct.pack('<I', ALLOCATOR))
    heap = data
    calls, snapshots, active = [], [], []

    def accounting(machine, va, size, user):
        contact, sizes = words(machine, machine.reg_read(UC_X86_REG_ESP) + 4, 2)
        assert machine.reg_read(UC_X86_REG_ECX) == OWNER and contact == OBJECT
        calls.append(('add' if va == ADD else 'remove', words(machine, sizes, 4)))
        clobber(machine)
        return_from_hook(machine, 8)

    hooks = contact_memory_hooks(calls, ALLOCATOR)
    hooks.extend([(ADD, accounting), (REMOVE, accounting)])

    def run(va, args):
        """Call the routine identified by its retail address and keep the resulting heap.

        Normalize vtables only in the snapshot saved for comparison.
        """
        nonlocal heap
        heap = bytearray(execute(uc, va if original else address(symbols, NAMES[va]), heap, args, OBJECT, hooks))
        normalized = bytearray(heap)
        if va == DESTROY:
            tables = [(0, 'c_sized_reference', 0x452c30), (8, 's_physlib_constraint_interface', 0x415340)]
        else:
            tables = [(0, 'c_physlib_default_contact_constraint', 0x4153c8), (8, 'c_physlib_default_contact_constraint', 0x4153b8)]
        for offset, name, table in tables:
            normalize_table(normalized, OBJECT - HEAP + offset, original, symbols, name, table)
        snapshots.append(normalized)

    def add_contact(index):
        run(ADD_POINT, [OUTPUT, OUTPUT + 4])
        contact_id = uc.reg_read(UC_X86_REG_EAX)
        assert contact_id not in active
        active.append(contact_id)
        point, prop = struct.unpack_from('<II', heap, OUTPUT - HEAP)
        # Populate caller-owned payload, including non-finite bit patterns.
        payload = random.Random(seed * 100 + index).randbytes(32)
        heap[point - HEAP:point - HEAP + 32] = payload
        heap[prop - HEAP + 8:prop - HEAP + 24] = payload[:16]

    run(CONSTRUCT, [])
    put(heap, OBJECT + 0x14, 'I', OWNER)
    for index in range(count):
        add_contact(index)
    for _ in range(min(3, len(active))):
        index = (seed + len(active) // 2) % len(active)
        run(REMOVE_POINT, [active.pop(index)])
    for index in range(count, count + 3):
        add_contact(index)
    while active:
        index = (seed * 7 + len(active) // 2) % len(active)
        run(REMOVE_POINT, [active.pop(index)])
    assert struct.unpack_from('<I', heap, OBJECT - HEAP + PROPERTIES_SIZE_OFFSET)[0] == 0
    run(DESTROY, [])
    # Every owned allocation, including replacements, is released once.
    allocated = sorted((call[1], call[2], call[3]) for call in calls if call[0] == 'allocate')
    released = sorted(call[1:] for call in calls if call[0] == 'release')
    assert allocated == released
    return snapshots, calls


def test_contact_storage_growth_and_reuse(solver_images):
    retail, compiled, symbols = solver_images
    for seed in range(64):
        data = bytearray(random.Random(seed + 4000).randbytes(65536))
        # Leave bit 15 clear so destruction skips the name registry.
        put(data, OBJECT + SIZE_AND_FLAGS_OFFSET, 'H', CONTACT_CONSTRAINT_SIZE)
        put(data, OWNER, 'I', OWNER_TABLE)
        put(data, OWNER_TABLE + 8, 'II', ADD, REMOVE)
        put(data, ALLOCATOR, 'I', MEMORY_TABLE)
        put(data, MEMORY_TABLE + 0x10, 'II', ALLOCATE, RELEASE)
        # The constraint has inline space for four properties and eight IDs.
        count = [0, 1, 4, 8, 9, 12, 17, 24][seed % 8]
        results = []
        for uc, original in [(retail, True), (compiled, False)]:
            results.append(exercise_storage(uc, original, symbols, data, seed, count))
        assert results[0] == results[1], seed
