"""Check how the world object constructor counts references and which transform,
tolerance and output buffer physlib_query_shape_get_bounds passes to the shape.

Run pytest tests/test_world_object_constructor.py with the solver_images fixture.
A hook stands in for the shape's virtual get_bounds method.
"""
import random
import struct

import pytest
pytest.importorskip('unicorn')
from unicorn import x86_const as r
from test_constraint_families import put, words, return_from_hook
from test_contact_lifecycle import clobber
from test_solver_rows import (
    HEAP, X87_PRECISIONS, STACK, STOP, WORLD_REGISTERS, run_call, solver_images,  # noqa: F401
)

OBJECT, SHAPE, WORLD, TOLERANCE, TABLE, OUTPUT = [HEAP + x for x in (0, 0x400, 0x800, 0xc00, 0xd00, 0xe00)]
BOUNDS = STOP + 0x10


def symbol(mapping, name):
    """Return the compiled address, selecting the constructor that takes
    a c_physlib_referenced_object pointer and a long.
    """
    found = {s.va for s in mapping.find(name)
             if name != 'c_physlib_world_object::c_physlib_world_object' or 'PAVc_physlib_referenced_object@@J@Z' in s.name}
    assert len(found) == 1, (name, found)
    return found.pop()


def world_object_case(seed):
    rng = random.Random(seed)
    data = bytearray(rng.getrandbits(8) for _ in range(65536))

    reference = [0, SHAPE, OBJECT][seed % 3]
    put(data, OBJECT + 4, '2H', rng.randrange(65536), rng.randrange(65536))
    put(data, SHAPE + 4, '2H', rng.randrange(65536), [0, 1, 2, 0x7fff, 0xfffe, 0xffff][seed // 3 % 6])
    broadphase_type = [0, 1, 0xffffffff, 0x80000000, rng.getrandbits(32)][seed % 5]
    return data, reference, broadphase_type


def call_method(uc, entry, args, seed, precision, hooks):
    """Call a method on OBJECT, check the calling convention and return EAX."""
    uc.mem_write(STACK, b'\xcc' * 65536)
    run_call(uc, entry, args, this=OBJECT, hooks=hooks, precision=precision,
             instruction_budget=10000, stack_offset=seed % 4 * 4, registers=WORLD_REGISTERS)
    assert uc.reg_read(r.UC_X86_REG_FPCW) == precision
    return uc.reg_read(r.UC_X86_REG_EAX)


def check_constructed_object(uc, table, data, reference, broadphase_type):
    assert words(uc, OBJECT)[0] == table
    constructed = bytearray(uc.mem_read(HEAP, 65536))
    # The two images have different vtable addresses. Check each address
    # above and clear it in both heap snapshots before comparing them.
    struct.pack_into('<I', constructed, 0, 0)
    assert constructed[4:6] == data[4:6]
    # After the vtable, size and reference count come the world pointer,
    # collidable body, broad-phase handle and property list.
    assert words(uc, OBJECT + 8, 13) == (
        0, reference, 0xffffffff, 0, 0, 0, 0, broadphase_type, 0, OBJECT, 0, 0, 0x80000000)
    expected_count = 2 if reference == OBJECT else 1
    assert struct.unpack('<H', uc.mem_read(OBJECT + 6, 2))[0] == expected_count
    if reference == SHAPE:
        old = struct.unpack_from('<H', data, SHAPE - HEAP + 6)[0]
        assert struct.unpack('<H', uc.mem_read(SHAPE + 6, 2))[0] == (old + 1) & 0xffff
    return constructed


def execute(uc, ctor, bounds, table, seed, precision):
    """Run both methods with the given x87 control word and expected vtable.

    Return heap snapshots after construction and the bounds query, plus
    the recorded calls to the shape's get_bounds method.
    """
    data, reference, broadphase_type = world_object_case(seed)
    uc.mem_write(HEAP, bytes(data))
    uc.mem_write(STOP, b'\xc3' * 4096)
    events = []

    def hook(machine, pc, size, unused):
        """Stand in for the shape's get_bounds method. Check its arguments
        and copy 32 bytes of the transform into the two-corner output buffer.
        """
        sp, this = machine.reg_read(r.UC_X86_REG_ESP), machine.reg_read(r.UC_X86_REG_ECX)
        transform, tolerance, output = words(machine, sp + 4, 3)
        assert this == SHAPE and transform == OBJECT + 0x80 and output == OUTPUT
        assert tolerance == words(machine, TOLERANCE + 8)[0]
        payload = bytes(machine.mem_read(transform, 32))
        events.append((this, transform, tolerance, output, payload))
        machine.mem_write(output, payload)
        machine.reg_write(r.UC_X86_REG_EAX, 0xabcdef01)
        clobber(machine)
        return_from_hook(machine, 12)

    hooks = [(BOUNDS, hook)]
    assert call_method(uc, ctor, (reference, broadphase_type), seed, precision, hooks) == OBJECT
    constructed = check_constructed_object(uc, table, data, reference, broadphase_type)
    # Give the placed shape a world and a collision shape. Its bounds
    # query reads world->tolerance->value and calls get_bounds in slot 6.
    for at, val in [(OBJECT + 8, WORLD), (OBJECT + 12, SHAPE), (SHAPE, TABLE),
                    (TABLE + 24, BOUNDS), (WORLD + 0xcc, TOLERANCE)]:
        uc.mem_write(at, struct.pack('<I', val))
    call_method(uc, bounds, (OUTPUT,), seed, precision, hooks)
    final = bytearray(uc.mem_read(HEAP, 65536))
    struct.pack_into('<I', final, 0, 0)
    assert len(events) == 1
    return bytes(constructed), bytes(final), tuple(events)


@pytest.mark.parametrize('precision', X87_PRECISIONS)
def test_world_object_constructor_and_bounds(solver_images, precision):
    retail, compiled, mapping = solver_images
    ctor = symbol(mapping, 'c_physlib_world_object::c_physlib_world_object')
    bounds = symbol(mapping, 'c_physlib_placed_query_volume::physlib_query_shape_get_bounds')
    tables = {s.va for s in mapping.symbols if s.name.startswith('??_7c_physlib_world_object@@')}
    assert len(tables) == 1
    for seed in range(128):
        actual = execute(compiled, ctor, bounds, next(iter(tables)), seed, precision)
        expected = execute(retail, 0x30b340, 0x312760, 0x413790, seed, precision)
        assert actual == expected, (seed, precision)
