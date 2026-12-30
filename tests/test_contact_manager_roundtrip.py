"""Check how the contact manager adds, updates and removes collision points.
Each refresh updates the points. Listeners hear about a refresh only when
the notification countdown reaches zero.

Pytest supplies both images through the solver_images fixture from
test_solver_rows. Unicorn runs contact storage and listener dispatch.
Hooks handle allocation, solver accounting, entity and world registration,
motion queries and the individual listener callbacks.
"""
import random
import struct

import pytest
pytest.importorskip('unicorn')
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_ECX, UC_X86_REG_ESP
from test_solver_rows import HEAP, STOP, solver_images  # noqa: F401
from test_constraint_families import address, member, put, words, execute, return_from_hook
from test_contact_storage_roundtrip import ALLOCATE, RELEASE, contact_memory_hooks
from test_contact_lifecycle import normalize_table, clobber

MANAGER, WORLD, OWNER = HEAP + 0x1000, HEAP + 0x2000, HEAP + 0x2400
CONSTRAINT = MANAGER + 0x10
ENTITIES = HEAP + 0x3000, HEAP + 0x3200
BODIES = HEAP + 0x3400, HEAP + 0x3500
MOTIONS = HEAP + 0x3600, HEAP + 0x3800
ALLOCATOR, MEMORY_TABLE, OWNER_TABLE, MOTION_TABLE = [HEAP + v for v in (0x4000, 0x4100, 0x4200, 0x4300)]
LISTENERS, LISTENER_TABLE, ARRAYS = HEAP + 0x4400, HEAP + 0x4600, HEAP + 0x4700
POINT, STEP_INPUT, RESULTS, CONTACT_POINTS = [HEAP + v for v in (0x5000, 0x5100, 0x6000, 0x7000)]
# Refresh reuses the step input buffer for the collision output.
COLLISION_OUTPUT = STEP_INPUT
ID_OUTPUT, ID_BUFFER = HEAP + 0x7100, HEAP + 0x7200
ADD, REMOVE, VELOCITY = STOP + 0x120, STOP + 0x130, STOP + 0x140
EVENTS = STOP + 0x150, STOP + 0x160, STOP + 0x170

# These slots follow the destructor in physlib_constraint_manager.h.
ADD_CONTACT, REMOVE_CONTACT, PROCESSED, CLEANUP = 1, 2, 3, 4
PROPERTY, POINT_BY_ID, COLLECT_IDS = 5, 6, 7


def manager_case(seed):
    data = bytearray(65536)
    # Set size_and_flags on the manager and embedded constraint, then hook
    # allocator slots 4-5, owner slots 2-3, motion slot 22 and listener slots 0-2.
    put(data, MANAGER + 4, 'H', 0x120)
    put(data, CONSTRAINT + 4, 'H', 0x110)
    put(data, ALLOCATOR, 'I', MEMORY_TABLE)
    put(data, MEMORY_TABLE + 0x10, 'II', ALLOCATE, RELEASE)
    put(data, OWNER, 'I', OWNER_TABLE)
    put(data, OWNER_TABLE + 8, 'II', ADD, REMOVE)
    put(data, MOTION_TABLE + 0x58, 'I', VELOCITY)
    put(data, LISTENER_TABLE, 'III', *EVENTS)
    # Substep time sits at +0x30 in the step state. Bit 31 marks borrowed storage.
    put(data, STEP_INPUT + 0x30, 'f', 1 / 60)
    put(data, ID_OUTPUT, 'III', ID_BUFFER, 0, 0x80000000 | 32)
    sources = [WORLD, *ENTITIES]
    # Entities store the reference count at +6, motion at +0x3c, friction and restitution
    # at +0x4c and the report delay at +0x5c. The hook reads velocity from motion +0x10.
    # Inverse mass is at +0x2c.
    for i, entity in enumerate(ENTITIES):
        put(data, entity + 6, 'H', 20 + i)
        put(data, entity + 0x3c, 'I', MOTIONS[i])
        put(data, entity + 0x4c, 'ff', 0.3 + i * 0.1, 0.2 + i * 0.3)
        put(data, entity + 0x5c, 'H', [0, 1, 7, 65535][(seed + i) % 4])
        put(data, BODIES[i] + 0x20, 'I', entity)
        put(data, MOTIONS[i], 'I', MOTION_TABLE)
        put(data, MOTIONS[i] + 0x10, '4f', 1 + i, 2 - i, 0.5 * i, 0)
        put(data, MOTIONS[i] + 0x2c, 'f', 0.5 + i)
    # Contact listeners sit at +0xb4 on the world and +0x60 on each entity.
    for i, source in enumerate(sources):
        array = ARRAYS + i * 0x20
        put(data, source + (0xb4 if i == 0 else 0x60), 'III', array, 3, 3)
        for j in range(3):
            listener = LISTENERS + (i * 3 + j) * 0x10
            put(data, listener, 'III', LISTENER_TABLE, i, j)
            put(data, array + 4 * j, 'I', 0 if j == 1 else listener)
    return data, sources


def manager_hooks(symbols, original, seed, sources, calls):
    names = {0x30bdc0: 'c_physlib_entity_constraint_list::physlib_entity_add_constraint_listener',
             0x30bcc0: 'c_physlib_constraint_entity_view::physlib_entity_remove_constraint_listener',
             0x30d2b0: 's_physlib_world_constraint_view::physlib_world_add_constraint',
             0x30ca30: 'c_physlib_world_constraint_removal_view::physlib_world_remove_constraint'}

    def accounting(machine, va, size, user):
        constraint, sizes = words(machine, machine.reg_read(UC_X86_REG_ESP) + 4, 2)
        assert constraint == CONSTRAINT and machine.reg_read(UC_X86_REG_ECX) == OWNER
        calls.append(('add_size' if va == ADD else 'remove_size', words(machine, sizes, 4)))
        clobber(machine)
        return_from_hook(machine, 8)

    def velocity(machine, va, size, user):
        point, output = words(machine, machine.reg_read(UC_X86_REG_ESP) + 4, 2)
        assert point == POINT
        motion = machine.reg_read(UC_X86_REG_ECX)
        machine.mem_write(output, bytes(machine.mem_read(motion + 0x10, 16)))
        clobber(machine)
        return_from_hook(machine, 8)

    def entity_ownership(machine, va, size, user):
        constraint, = words(machine, machine.reg_read(UC_X86_REG_ESP) + 4, 1)
        calls.append(('entity', machine.reg_read(UC_X86_REG_ECX), constraint))
        clobber(machine)
        return_from_hook(machine, 4)

    def register(machine, va, size, user):
        constraint, = words(machine, machine.reg_read(UC_X86_REG_ESP) + 4, 1)
        assert constraint == CONSTRAINT
        machine.mem_write(constraint + 0x14, struct.pack('<I', OWNER))
        calls.append(('world_add', constraint))
        clobber(machine)
        return_from_hook(machine, 4)

    def unregister(machine, va, size, user):
        output, constraint = words(machine, machine.reg_read(UC_X86_REG_ESP) + 4, 2)
        calls.append(('world_remove', constraint))
        machine.mem_write(output, b'\x01')
        machine.reg_write(UC_X86_REG_EAX, output)
        clobber(machine)
        return_from_hook(machine, 8)

    def event(machine, va, size, user):
        """Record listener calls for creation (0), removal (1) and refresh (2)."""
        kind = EVENTS.index(va)
        listener = machine.reg_read(UC_X86_REG_ECX)
        source_index, index = words(machine, listener + 4, 2)
        event_, = words(machine, machine.reg_read(UC_X86_REG_ESP) + 4, 1)
        payload = bytes(machine.mem_read(event_, 20 if kind else 36))
        # Creation and removal leave two padding bytes after the ID.
        # A refresh starts with a four-byte manager pointer.
        if kind != 2:
            payload = payload[:2] + payload[4:]
        calls.append(('event', kind, source_index, index, payload))
        expected_receiving_entity = 0 if source_index == 0 else sources[source_index]
        assert words(machine, event_ + 0x10, 1)[0] == expected_receiving_entity
        # Clear this listener's slot during delivery. Dispatch closes the gap afterward.
        if kind == 2 and index == 2 and seed & 1:
            array = ARRAYS + source_index * 0x20
            for j in range(3):
                if words(machine, array + 4 * j, 1)[0] == listener:
                    machine.mem_write(array + 4 * j, bytes(4))
        clobber(machine)
        return_from_hook(machine, 4)

    hooks = contact_memory_hooks(calls)
    hooks.extend([(ADD, accounting), (REMOVE, accounting), (VELOCITY, velocity)])
    hooks.extend((v, event) for v in EVENTS)
    for va, callback in [(0x30bdc0, entity_ownership), (0x30bcc0, entity_ownership),
                         (0x30d2b0, register), (0x30ca30, unregister)]:
        hooks.append((va if original else address(symbols, names[va]), callback))
    return hooks


def exercise_manager(uc, original, symbols, constructor, data, sources, seed, precision):
    uc.mem_write(0x480118 if original else address(symbols, 'g_physlib_memory_allocator'), struct.pack('<I', ALLOCATOR))
    heap = data
    calls, snapshots, active = [], [], []
    hooks = manager_hooks(symbols, original, seed, sources, calls)

    def run(entry, args, destroyed=False):
        """Run one call and return EAX. Normalize vtables only in the saved snapshot."""
        nonlocal heap
        heap = bytearray(execute(uc, entry, heap, args, MANAGER, hooks, precision))
        normalized = bytearray(heap)
        tables = [(0, 'c_physlib_contact_constraint_manager', 0x415074),
                  (0x10, 'c_physlib_default_contact_constraint', 0x4153c8),
                  (0x18, 'c_physlib_default_contact_constraint', 0x4153b8)]
        if destroyed:
            tables = [(0, 'c_physlib_referenced_object', 0x452c30), (0x10, 'c_sized_reference', 0x452c30),
                      (0x18, 's_physlib_constraint_interface', 0x415340)]
        for offset, name, table in tables:
            normalize_table(normalized, MANAGER - HEAP + offset, original, symbols, name, table)
        snapshots.append(normalized)
        return uc.reg_read(UC_X86_REG_EAX)

    def virtual(slot, args):
        table, = struct.unpack_from('<I', heap, MANAGER - HEAP)
        entry, = words(uc, table + slot * 4, 1)
        return run(entry, args, destroyed=slot == CLEANUP)

    def add_contacts():
        count = [1, 4, 9, 17][seed % 4]
        for i in range(count):
            put(heap, POINT, '8f', 0.1 * i, 0.2, -0.3, 0.4, 0.5, -0.6, 0.7, 0)
            contact_id = virtual(ADD_CONTACT, [*BODIES, STEP_INPUT, POINT]) & 0xffff
            assert contact_id != 0xffff and contact_id not in active
            active.append(contact_id)
            point = virtual(POINT_BY_ID, [contact_id])
            prop = virtual(PROPERTY, [contact_id])
            points, = struct.unpack_from('<I', heap, CONSTRAINT - HEAP + 0x34)
            properties, = struct.unpack_from('<I', heap, CONSTRAINT - HEAP + 0x90)
            assert point == points + i * 32
            assert prop == properties + i * 28

    def refresh_and_remove_contacts():
        for cycle in range(3):
            for i, contact_id in enumerate(reversed(active)):
                payload = random.Random(seed * 1000 + cycle * 100 + i).randbytes(32)
                heap[RESULTS - HEAP + i * 48:RESULTS - HEAP + i * 48 + 32] = payload
                put(heap, RESULTS + i * 48 + 32, 'H', contact_id)
            put(heap, CONTACT_POINTS, 'II', RESULTS, len(active))
            put(heap, COLLISION_OUTPUT, 'I', CONTACT_POINTS)
            virtual(PROCESSED, [*BODIES, POINT, COLLISION_OUTPUT])
            put(heap, ID_OUTPUT + 4, 'I', 0)
            virtual(COLLECT_IDS, [ID_OUTPUT])
            size, = struct.unpack_from('<I', heap, ID_OUTPUT - HEAP + 4)
            collected = list(struct.unpack_from('<' + 'H' * size, heap, ID_BUFFER - HEAP))
            assert collected == sorted(active)
            if active:
                virtual(REMOVE_CONTACT, [active.pop((seed + cycle) % len(active))])

    run(0x319110 if original else constructor, [WORLD, *ENTITIES])
    add_contacts()
    refresh_and_remove_contacts()
    while active:
        virtual(REMOVE_CONTACT, [active.pop()])
    virtual(CLEANUP, [])
    allocated = sorted(c[1:] for c in calls if c[0] == 'allocate')
    released = sorted(c[1:] for c in calls if c[0] == 'release' and c[1] != MANAGER)
    assert allocated == released
    # 0x120 is the manager size and 0x1d is k_physlib_contact_manager_memory_class.
    assert ('release', MANAGER, 0x120, 0x1d) in calls
    return snapshots, calls


@pytest.mark.parametrize('precision', [0x7f, 0x27f, 0x37f])
def test_constructed_contact_manager_interface(solver_images, precision):
    retail, compiled, symbols = solver_images
    constructor = member(symbols, '??0c_physlib_contact_constraint_manager@@QAE@PAVc_physlib_world_constraint_removal_view@@')
    for seed in range(32):
        data, sources = manager_case(seed)
        results = []
        for uc, original in [(retail, True), (compiled, False)]:
            results.append(exercise_manager(uc, original, symbols, constructor,
                                            data, sources, seed, precision))
        assert results[0] == results[1], (precision, seed)
