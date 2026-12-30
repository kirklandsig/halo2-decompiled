"""Compare contact creation and refresh in the retail XBE and checker image.

The contact_images fixture resolves notification addresses in solver_images.
Unicorn runs the managers' add and processed methods. Hooks supply
velocities and record the events sent to the world and each entity.
"""
import random
import struct

import pytest

pytest.importorskip('unicorn')
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_ECX, UC_X86_REG_ESP
from test_solver_rows import HEAP, STACK, STOP, run_call, symbol, solver_images  # noqa: F401
from test_constraint_families import put, words, return_from_hook

MANAGER, WORLD = HEAP + 0x1000, HEAP + 0x2000
BODIES = (HEAP + 0x3000, HEAP + 0x3100)
ENTITIES = (HEAP + 0x4000, HEAP + 0x4100)
MOTIONS = (HEAP + 0x5000, HEAP + 0x5100)
VTABLE, POINT = HEAP + 0x5200, HEAP + 0x5300
IDS, POINTS, RESULTS = HEAP + 0x6000, HEAP + 0x6100, HEAP + 0x6800
CONTACT_POINTS, COLLISION_OUTPUT = HEAP + 0x7000, HEAP + 0x7100
VELOCITY_CALL = STOP + 0x100
ADD = 0x318a90
PROCESSED = 0x318fb0
WORLD_CREATED = 0x318320
ENTITY_CREATED = 0x315d20
WORLD_PROCESSED = 0x318440
ENTITY_UPDATED = 0x315e00


@pytest.fixture(scope='module')
def contact_images(solver_images):
    """Return the two machines and the checker's contact entry points."""
    retail, compiled, symbols = solver_images
    names = {
        ADD: 'c_physlib_simple_contact_manager::add',
        PROCESSED: 'c_physlib_contact_constraint_manager::processed',
        WORLD_CREATED: 'physlib_world_notify_contact_created',
        ENTITY_CREATED: 'physlib_entity_body_report_new_contact',
        WORLD_PROCESSED: 'physlib_world_notify_contacts_processed',
        ENTITY_UPDATED: 'physlib_entity_notify_contacts_updated',
    }
    addresses = {va: symbol(symbols, name, hint='rebuild the image with the contact sources')
                 for va, name in names.items()}
    return retail, compiled, addresses


def contact_case(va, seed):
    """Return a seeded heap and stack arguments for the method at retail address va."""
    rng = random.Random(seed)
    data = bytearray(65536)

    def vector(address):
        put(data, address, '4f', *(rng.uniform(-10, 10) for _ in range(4)))

    put(data, MANAGER + 8, 'I', WORLD)
    # Motion vtable slot 22 (+0x58) is velocity_at.
    put(data, VTABLE + 0x58, 'I', VELOCITY_CALL)
    # On each entity, +0x3c is the motion, +0x5c is the contact report delay
    # and +0x64 is the contact listener count.
    for i in range(2):
        put(data, BODIES[i] + 0x20, 'I', ENTITIES[i])
        put(data, ENTITIES[i] + 0x3c, 'I', MOTIONS[i])
        put(data, ENTITIES[i] + 0x5c, 'H', [0, 1, 7, 65535][(seed + i) % 4])
        put(data, ENTITIES[i] + 0x64, 'I', (seed >> i) & 1)
        put(data, MOTIONS[i], 'I', VTABLE)
        vector(MOTIONS[i] + 0x10)
    vector(POINT)
    vector(POINT + 0x10)
    # Exercise signed zero, infinities and NaNs as well as ordinary inputs.
    if seed % 8 == 0:
        special = [0, 0x80000000, 0x7f800000, 0xff800000, 0x7fc12345][seed // 8 % 5]
        put(data, MOTIONS[0] + 0x10, 'I', special)
        put(data, POINT + 0x10, 'I', special)
    if va == ADD:
        put(data, MANAGER + 0xc, 'II', *ENTITIES)
        # The simple manager ignores its third argument.
        args = [*BODIES, COLLISION_OUTPUT, POINT]
    else:
        # The constraint manager decrements this countdown before testing for zero.
        put(data, MANAGER + 0xc, 'i', [0, 1, 2, -1][seed // 4 % 4])
        put(data, MANAGER + 0x30, 'I', IDS)
        put(data, MANAGER + 0x44, 'I', POINTS)
        count = [0, 1, 2, 7][seed % 4]
        put(data, CONTACT_POINTS, 'II', RESULTS, count)
        put(data, COLLISION_OUTPUT, 'I', CONTACT_POINTS)
        for i in range(8):
            put(data, IDS + i, 'B', (7 - i) if seed & 1 else i % 3)
            vector(POINTS + i * 32)
            vector(POINTS + i * 32 + 16)
            vector(RESULTS + i * 48)
            vector(RESULTS + i * 48 + 16)
            put(data, RESULTS + i * 48 + 32, 'H', i)
        args = [*BODIES, POINT, COLLISION_OUTPUT]
    return data, args


def run_contact(uc, entry, dispatch, va, data, args):
    """Run entry in this image. The retail address va identifies the method.

    dispatch maps this image's notification addresses to listener groups.
    Return the heap, events, motion queries and contact ID (None for processed).
    """
    uc.mem_write(HEAP, bytes(data))
    uc.mem_write(STACK, b'\xcd' * 65536)
    events = []
    velocities = []

    def hook(uc, address, size, _):
        call_sp = uc.reg_read(UC_X86_REG_ESP)
        first, second = words(uc, call_sp + 4, 2)
        if address == VELOCITY_CALL:
            motion = uc.reg_read(UC_X86_REG_ECX)
            assert motion in MOTIONS and first == POINT
            velocities.append(motion)
            uc.mem_write(second, bytes(uc.mem_read(motion + 0x10, 16)))
            cleanup = 8
        else:
            kind = dispatch[address]
            receiving_entity = 0 if kind == 'world' else first
            uc.mem_write(second + 0x10, struct.pack('<I', receiving_entity))
            if va == ADD:
                point = struct.unpack('<I', uc.mem_read(second + 0x14, 4))[0]
                # Compare the copied point's contents in place of its stack address.
                event = (bytes(uc.mem_read(second, 20)), bytes(uc.mem_read(point, 32)),
                         bytes(uc.mem_read(second + 0x18, 8)))
                # Later listeners must observe changes to the temporary event
                # and copied point, without changing the caller's point.
                uc.mem_write(point, struct.pack('<f', len(events) + 10.0))
                uc.mem_write(second + 0x1c, struct.pack('<f', len(events) + 20.0))
            else:
                event = bytes(uc.mem_read(second, 20))
            events.append((kind, first, event))
            cleanup = 0
        return_from_hook(uc, cleanup)

    hooks = [(target, hook) for target in (VELOCITY_CALL, *dispatch)]
    run_call(uc, entry, args, MANAGER, hooks, instruction_budget=10000)
    result = uc.reg_read(UC_X86_REG_EAX) & 0xffff if va == ADD else None
    return bytes(uc.mem_read(HEAP, 65536)), events, velocities, result


@pytest.mark.parametrize('va', [ADD, PROCESSED], ids=hex)
def test_contact_callbacks_agree_with_retail(contact_images, va):
    retail, compiled, addresses = contact_images
    world, entity = (WORLD_CREATED, ENTITY_CREATED) if va == ADD else (WORLD_PROCESSED, ENTITY_UPDATED)
    for seed in range(128):
        data, args = contact_case(va, seed)
        expected = run_contact(retail, va, {world: 'world', entity: 'entity'}, va, data, args)
        actual = run_contact(compiled, addresses[va],
                             {addresses[world]: 'world', addresses[entity]: 'entity'}, va, data, args)
        assert actual == expected, (hex(va), seed)
        if va == ADD:
            assert actual[2] == list(MOTIONS)
            assert actual[3] == 0
            assert actual[0][POINT - HEAP:POINT - HEAP + 32] == data[POINT - HEAP:POINT - HEAP + 32]
