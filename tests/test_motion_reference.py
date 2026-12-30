"""Check how the motion deactivator copies and changes its name and when its
destructor frees the object that tracks whether a body can rest.

Pytest supplies both images through solver_images. After construction, the
test replaces the registry's copy_name and set_name and the allocator's
release_block. The object's own virtual functions run in each image.
"""
import struct

import pytest
pytest.importorskip('unicorn')
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_ECX, UC_X86_REG_ESP
from test_constraint_families import words, return_from_hook
from test_contact_lifecycle import clobber, normalize_table
from test_solver_rows import HEAP, STOP, run_call, symbol as address, solver_images  # noqa: F401
from test_constraint_initialization import CASES, OBJECT, symbol_address, execute as construct

REGISTRY, ALLOCATOR, TABLE, BUFFER, NAME = [HEAP + n for n in (0x3000, 0x3100, 0x3200, 0x3300, 0x3400)]
RELEASE = STOP + 0x100
RELEASE_BLOCK_SLOT = 5
# The deactivator inherits slots 0 through 4 from its named reference base.
DESTRUCTOR, COPY_NAME, SET_NAME, GET_TYPE_DESCRIPTOR, ADD_REFERENCED_OBJECT = range(5)
KIND = 7
MOTION_DEACTIVATOR_KIND = 2


def registry_and_allocator_hooks(symbols, original, calls):
    def copy_name(machine, va, size, user):
        object_, buffer, length = words(machine, machine.reg_read(UC_X86_REG_ESP) + 4, 3)
        assert object_ == OBJECT and machine.reg_read(UC_X86_REG_ECX) == REGISTRY
        calls.append(('copy', object_, buffer, length))
        if length:
            text = b'motion-test'[:length - 1] + b'\0'
            machine.mem_write(buffer, text)
        # Return the full length of "motion-test" even when the buffer is too small.
        machine.reg_write(UC_X86_REG_EAX, 11)
        clobber(machine)
        return_from_hook(machine, 12)

    def set_name(machine, va, size, user):
        object_, name = words(machine, machine.reg_read(UC_X86_REG_ESP) + 4, 2)
        assert object_ == OBJECT and machine.reg_read(UC_X86_REG_ECX) == REGISTRY
        flag, = struct.unpack('<H', machine.mem_read(OBJECT + 4, 2))
        calls.append(('set', object_, name, flag))
        clobber(machine)
        return_from_hook(machine, 8)

    def release(machine, va, size, user):
        args = words(machine, machine.reg_read(UC_X86_REG_ESP) + 4, 3)
        # release_block takes the address, allocation size and deactivator tag.
        assert args == (OBJECT, 0x60, 0x26)
        assert machine.reg_read(UC_X86_REG_ECX) == ALLOCATOR
        calls.append(('release', args))
        clobber(machine)
        return_from_hook(machine, 12)

    return [(0x2d7120 if original else address(symbols, 'c_reference_name_registry::copy_name'), copy_name),
            (0x2d7180 if original else address(symbols, 'c_reference_name_registry::set_name'), set_name),
            (RELEASE, release)]


def run_motion_calls(uc, symbols, original, kind, seed, retail_ctor, prefix):
    uc.mem_write(HEAP, bytes(65536))
    construct(uc, retail_ctor if original else symbol_address(symbols, prefix), kind, seed)
    # The allocation is 0x60 bytes. Bit 15 tells copy_name to consult the registry.
    uc.mem_write(OBJECT + 4, struct.pack('<H', 0x60 | (0x8000 if seed & 1 else 0)))
    uc.mem_write(0x480118 if original else address(symbols, 'g_physlib_memory_allocator'), struct.pack('<I', ALLOCATOR))
    uc.mem_write(0x48011c if original else address(symbols, 'g_physlib_object_name_registry'), struct.pack('<I', REGISTRY))
    uc.mem_write(ALLOCATOR, struct.pack('<I', TABLE))
    uc.mem_write(TABLE + 4 * RELEASE_BLOCK_SLOT, struct.pack('<I', RELEASE))
    uc.mem_write(NAME, b'motion-test\0')
    calls, snapshots = [], []
    hooks = registry_and_allocator_hooks(symbols, original, calls)

    def call(slot, args, result=False):
        """Call OBJECT's vtable slot with stack arguments and return EAX.

        Record the heap after every call. Include EAX in the comparison
        only when result is true.
        """
        table, = words(uc, OBJECT)
        entry, = words(uc, table + slot * 4)
        run_call(uc, entry, args, this=OBJECT, hooks=hooks, instruction_budget=10000)
        heap = bytearray(uc.mem_read(HEAP, 65536))
        # Destruction leaves the sized reference's vtable in the object.
        if slot == DESTRUCTOR:
            name, expected = 'c_sized_reference', 0x452c30
        else:
            name, expected = 'c_physlib_motion_deactivator', 0x414abc
        if not original:
            # Require the unique primary table even if other base tables exist.
            assert words(uc, OBJECT)[0] == symbol_address(symbols, '??_7' + name + '@@6B@')
        normalize_table(heap, OBJECT - HEAP, original, symbols, name, expected)
        value = uc.reg_read(UC_X86_REG_EAX)
        snapshots.append((heap, value if result else None))
        return value

    length = [0, 1, 5, 32][seed % 4]
    assert call(COPY_NAME, [BUFFER, length], True) == (11 if seed & 1 else 0)
    name = NAME if seed % 3 else 0
    call(SET_NAME, [name])
    assert call(COPY_NAME, [BUFFER, length], True) == (11 if name else 0)
    type_descriptor = call(GET_TYPE_DESCRIPTOR, [])
    assert type_descriptor == (0x4806f8 if original else address(symbols, 'g_physlib_motion_deactivator_type'))
    call(ADD_REFERENCED_OBJECT, [seed])
    assert call(KIND, [], True) == MOTION_DEACTIVATOR_KIND
    # Slot 0 destroys the object. Bit 0 requests release of its storage too.
    flags = [0, 1, 2, 3, 0x80000001, 0xffffffff][seed % 6]
    assert call(DESTRUCTOR, [flags], True) == OBJECT
    assert len([c for c in calls if c[0] == 'release']) == bool(flags & 1)
    if name:
        assert ('set', OBJECT, 0, 0x60) in calls
    return snapshots, calls


@pytest.mark.parametrize('kind', ['entity', 'serialized'])
def test_motion_registry_and_deleting_destructor(solver_images, kind):
    retail, compiled, symbols = solver_images
    retail_ctor, prefix = CASES[kind]
    for seed in range(96):
        results = []
        for uc, original in [(retail, True), (compiled, False)]:
            results.append(run_motion_calls(uc, symbols, original, kind, seed, retail_ctor, prefix))
        assert results[0] == results[1], (kind, seed)
