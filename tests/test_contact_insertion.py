"""Check how the add methods on a contact constraint and its manager assign
an ID and store a new collision point.

Pytest supplies both images through the solver_images fixture from test_solver_rows.

Requires Unicorn, the local retail XBE and a checker image. Array allocation,
world registration, motion queries and listeners use deterministic hooks.
Insertion, shifting, ID allocation and the contact calculations execute normally.
"""
import math
import random
import struct

import pytest

pytest.importorskip('unicorn')
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_ECX, UC_X86_REG_ESP
from test_constraint_families import put, words, return_from_hook
from test_solver_rows import HEAP, STACK, STOP, run_call, symbol, solver_images  # noqa: F401

MANAGER, WORLD, OWNER = HEAP + 0x1000, HEAP + 0x2000, HEAP + 0x2100
CONSTRAINT = MANAGER + 0x10
BODIES = HEAP + 0x3000, HEAP + 0x3100
ENTITIES = HEAP + 0x3600, HEAP + 0x3700
ALT_BODY, ALT_ENTITY = HEAP + 0x3a00, HEAP + 0x3b00
MOTIONS = HEAP + 0x4000, HEAP + 0x4100
MOTION_TABLE, OWNER_TABLE, MANAGER_TABLE = HEAP + 0x4200, HEAP + 0x4300, HEAP + 0x4400
INPUT, POINT, OUTPUT = HEAP + 0x4500, HEAP + 0x4600, HEAP + 0x4700
IDS, POINTS, PROPERTIES = HEAP + 0x4e00, HEAP + 0x5000, HEAP + 0x7000
VELOCITY, ADD_SIZES, REMOVE = STOP + 0x100, STOP + 0x110, STOP + 0x120
ADD_POINT = 0x31be80
ADD_CONTACT = 0x318c10
SET_CAPACITY = 0x2d9160
DOUBLE_CAPACITY = 0x2d91d0
ADD_CONSTRAINT = 0x30d2b0
WORLD_CREATED = 0x318320
ENTITY_CREATED = 0x315d20
NAMES = {
    ADD_POINT: 's_physlib_contact_constraint_prefix::add',
    ADD_CONTACT: 'c_physlib_contact_constraint_manager::add',
    SET_CAPACITY: 'physlib_array_set_capacity',
    DOUBLE_CAPACITY: 'physlib_array_double_capacity',
    ADD_CONSTRAINT: 's_physlib_world_constraint_view::physlib_world_add_constraint',
    WORLD_CREATED: 'physlib_world_notify_contact_created',
    ENTITY_CREATED: 'physlib_entity_body_report_new_contact',
}


def contact_case(seed):
    """Build a seeded heap for both insertion methods.

    Extra properties force insertion to shift the tail of the array.
    The manager refuses insertion when the property count exceeds 250.
    """
    rng = random.Random(seed)
    data = bytearray(b'\xcd' * 65536)
    count = [0, 1, 2, 3, 7, 250, 251][seed % 7]
    property_count = count + [0, 1, 3][seed % 3]
    # Bit 31 of each capacity marks storage the array does not own.
    flag = (seed & 1) << 31
    put(data, MANAGER, 'I', MANAGER_TABLE)
    put(data, MANAGER_TABLE + 8, 'I', REMOVE)
    put(data, MANAGER + 8, 'I', WORLD)
    put(data, OWNER, 'I', OWNER_TABLE)
    put(data, OWNER_TABLE + 8, 'I', ADD_SIZES)
    put(data, CONSTRAINT + 0x14, 'I', OWNER)
    put(data, CONSTRAINT + 0x34, '3I', POINTS, count, flag | (count + seed % 2))
    put(data, CONSTRAINT + 0x90, '3I', PROPERTIES, property_count,
        flag | (property_count + seed // 2 % 2))
    # Insertion sets the point-added bit in solver_data.flags at +0x50.
    put(data, CONSTRAINT + 0x50, 'I', seed << 4)
    id_count = count + 2
    put(data, CONSTRAINT + 0x20, '3I', IDS, id_count, flag | (id_count + seed % 2))
    for i in range(id_count):
        # A free ID contains 0xff. Allocation reuses the highest free ID first.
        put(data, IDS + i, 'B', 0xff if seed % 3 and i % 5 == 0 else i % 250)
    data[POINTS - HEAP:POINTS - HEAP + count * 32] = rng.randbytes(count * 32)
    data[PROPERTIES - HEAP:PROPERTIES - HEAP + property_count * 28] = rng.randbytes(property_count * 28)
    # Nonzero flags at +24 pair this normal row with the previous row.
    for i in range(property_count):
        put(data, PROPERTIES + 28 * i + 24, 'H', (i + seed) % 3)
    put(data, MOTION_TABLE + 0x58, 'I', VELOCITY)
    for i in range(2):
        body = BODIES[i]
        for depth in range(seed % 3 + 1):
            parent = body + 0x200 if depth < seed % 3 else 0
            put(data, body + 0xc, 'I', parent)
            put(data, body + 0x20, 'I', ENTITIES[i])
            body = parent
        # Each entity stores motion at +0x3c, friction and restitution at +0x4c
        # and the listener count at +0x64. Motion holds the test velocity at +0x10
        # and inverse mass at +0x2c.
        put(data, ENTITIES[i] + 0x3c, 'I', MOTIONS[i])
        put(data, ENTITIES[i] + 0x4c, '2f', rng.uniform(0.05, 1), rng.uniform(0.05, 1))
        put(data, ENTITIES[i] + 0x64, 'I', (seed >> i) & 1)
        put(data, MOTIONS[i], 'I', MOTION_TABLE)
        put(data, MOTIONS[i] + 0x10, '4f', *(rng.uniform(-3, 3) for _ in range(4)))
        put(data, MOTIONS[i] + 0x2c, 'f', rng.uniform(0.1, 2))
    put(data, POINT, '8f', *(rng.uniform(-1, 1) for _ in range(8)))
    # Substep duration sits at +0x30 in the step state.
    put(data, INPUT + 0x30, 'f', 1 / 60)
    if seed % 17 == 0:
        special = [0, 0x80000000, 0x7f800000, 0xff800000, 0x7fc12345][seed // 17 % 5]
        put(data, POINT + 16, 'I', special)
    if seed % 23 == 0:
        for motion in MOTIONS:
            put(data, motion + 0x2c, 'f', 0)
    # A motion query may change a child body's parent before material lookup.
    # The replacement root has a null parent at +0xc and its entity at +0x20.
    put(data, ALT_BODY + 0xc, 'I', 0)
    put(data, ALT_BODY + 0x20, 'I', ALT_ENTITY)
    put(data, ALT_ENTITY + 0x4c, '2f', 0.9, 0.7)
    return data


def notify_contact(machine, kind, recipient, event_address, seed, events):
    machine.mem_write(event_address + 0x10, struct.pack('<I', 0 if kind == WORLD_CREATED else recipient))
    # Skip the two padding bytes between the contact ID and manager pointer.
    event = bytes(machine.mem_read(event_address, 2)) + bytes(machine.mem_read(event_address + 4, 32))
    events.append((kind, recipient, event))
    property_address = words(machine, event_address + 0x18, 1)[0]
    # The manager reads restitution, separation and inverse mass after notification.
    if seed % 4 == 0:
        machine.mem_write(property_address + 12, struct.pack('<f', 0.25))
        machine.mem_write(POINT + 12, struct.pack('<f', 0.125))
        machine.mem_write(MOTIONS[0] + 0x2c, struct.pack('<f', 1.5))
    # Only a rejection value of 1 removes the contact. Also try 2.
    if seed % 5 == 0:
        machine.mem_write(event_address + 0x20, struct.pack('<I', 1))
    elif seed % 11 == 0:
        machine.mem_write(event_address + 0x20, struct.pack('<I', 2))


def insertion_hook(uc, addresses, seed):
    """Return a callback and six lists it fills during insertion, one per kind of call."""
    events, grows, velocities, sizes, removals, registrations = [], [], [], [], [], []
    remap = {address: retail for retail, address in addresses.items()}

    def grow(array, capacity, width):
        old, length, _ = words(uc, array, 3)
        target = {CONSTRAINT + 0x20: HEAP + 0xd000,
                  CONSTRAINT + 0x34: HEAP + 0x9000,
                  CONSTRAINT + 0x90: HEAP + 0xb000}[array]
        grows.append((array, capacity, width))
        uc.mem_write(target, bytes(uc.mem_read(old, length * width)))
        uc.mem_write(array, struct.pack('<3I', target, length, capacity))

    def hook(machine, address, size, _):
        kind = remap.get(address, address)
        call_sp = machine.reg_read(UC_X86_REG_ESP)
        first, second = words(machine, call_sp + 4, 2)
        cleanup = 0
        if kind == SET_CAPACITY:
            width = words(machine, call_sp + 12, 1)[0]
            grow(first, second, width)
        elif kind == DOUBLE_CAPACITY:
            capacity = words(machine, first + 8, 1)[0] & 0x7fffffff
            grow(first, max(1, capacity * 2), second)
        elif kind == ADD_SIZES:
            assert machine.reg_read(UC_X86_REG_ECX) == OWNER and first == CONSTRAINT
            sizes.append(words(machine, second, 4))
            cleanup = 8
        elif kind == ADD_CONSTRAINT:
            assert machine.reg_read(UC_X86_REG_ECX) == WORLD and first == CONSTRAINT
            registrations.append(first)
            machine.reg_write(UC_X86_REG_EAX, first)
            cleanup = 4
        elif kind == VELOCITY:
            motion = machine.reg_read(UC_X86_REG_ECX)
            assert motion in MOTIONS and first == POINT
            velocities.append(motion)
            machine.mem_write(second, bytes(machine.mem_read(motion + 0x10, 16)))
            if motion == MOTIONS[1] and seed % 13 == 0:
                machine.mem_write(BODIES[0] + 12, struct.pack('<I', ALT_BODY))
            cleanup = 8
        elif kind in (WORLD_CREATED, ENTITY_CREATED):
            notify_contact(machine, kind, first, second, seed, events)
        elif kind == REMOVE:
            assert machine.reg_read(UC_X86_REG_ECX) == MANAGER
            removals.append(first & 0xffff)
            cleanup = 4
        else:
            raise AssertionError(hex(kind))
        return_from_hook(machine, cleanup)

    return hook, (events, grows, velocities, sizes, removals, registrations)


def run_contact(uc, addresses, va, data, seed, precision):
    """Run add at the image address corresponding to retail address va.

    seed controls the hooks and precision sets the x87 control word.
    Return the final heap and a tuple containing the return value and call logs.
    """
    uc.mem_write(HEAP, bytes(data))
    uc.mem_write(STACK, b'\xcd' * 65536)
    args = [OUTPUT, OUTPUT + 4] if va == ADD_POINT else [*BODIES, INPUT, POINT]
    receiver = CONSTRAINT if va == ADD_POINT else MANAGER
    hook, logs = insertion_hook(uc, addresses, seed)
    targets = [addresses[v] for v in NAMES if v not in (ADD_POINT, ADD_CONTACT)]
    targets.extend((VELOCITY, ADD_SIZES, REMOVE))
    hooks = [(target, hook) for target in targets]
    run_call(uc, addresses[va], args, receiver, hooks, precision)
    result = uc.reg_read(UC_X86_REG_EAX) & (0xffff if va == ADD_CONTACT else 0xffffffff)
    return bytes(uc.mem_read(HEAP, 65536)), (result, *logs)


@pytest.mark.parametrize('va', [ADD_POINT, ADD_CONTACT], ids=hex)
@pytest.mark.parametrize('precision', [0x7f, 0x27f, 0x37f])
def test_contact_insertion_against_retail(solver_images, va, precision):
    retail, compiled, symbols = solver_images
    addresses = {va: symbol(symbols, name, hint='rebuild the checker image') for va, name in NAMES.items()}
    for seed in range(128):
        data = contact_case(seed)
        expected, expected_calls = run_contact(retail, {v: v for v in NAMES}, va, data, seed, precision)
        actual, actual_calls = run_contact(compiled, addresses, va, data, seed, precision)
        assert actual_calls == expected_calls, (hex(va), seed, precision, 'calls')
        allowed = set()
        # Velocity queries show that the manager passed the contact limit check.
        # Allow rounding differences only in the new property's impulse, bias,
        # friction, restitution and biased separation, in that order.
        if va == ADD_CONTACT and expected_calls[3]:
            index, = struct.unpack_from('<I', data, CONSTRAINT - HEAP + 0x38)
            properties, = struct.unpack_from('<I', expected, CONSTRAINT - HEAP + 0x90)
            allowed = {properties - HEAP + index * 28 + field for field in (0, 4, 8, 12, 20)}
        for offset in range(0, len(data), 4):
            rb, cb = expected[offset:offset + 4], actual[offset:offset + 4]
            if rb == cb:
                continue
            rf, cf = struct.unpack('<f', rb)[0], struct.unpack('<f', cb)[0]
            assert offset in allowed and (math.isclose(rf, cf, rel_tol=2e-6, abs_tol=2e-6)
                                          or math.isnan(rf) and math.isnan(cf)), (
                hex(va), seed, precision, hex(offset), rf, cf)
