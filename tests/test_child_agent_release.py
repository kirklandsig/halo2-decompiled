"""Compare tree-agent cleanup with retail, including the order of child
releases and the final destruction of the parent.

Run pytest tests/test_child_agent_release.py with Unicorn, the retail XBE
and a full checker build. test_solver_rows supplies the solver_images fixture.
"""
import random
import struct

import pytest
pytest.importorskip('unicorn')
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_ECX, UC_X86_REG_EDX, UC_X86_REG_ESP
from test_constraint_families import put, words, return_from_hook
from test_solver_rows import HEAP, STACK, STOP, run_call, symbol, solver_images  # noqa: F401

ENTRIES, CHILDREN, TABLES = HEAP + 256, HEAP + 1024, HEAP + 4096
DESTROY, RELEASE, ALTERNATE_RELEASE, ALTERNATE_DESTROY = STOP + 16, STOP + 32, STOP + 48, STOP + 64


def child_array(seed):
    """Build the parent, its array of child pointers and two vtables for each type."""
    rng = random.Random(seed)
    count = [0, 1, 2, 3, 8, 17, 24, 32][seed % 8]
    data = bytearray(b'\xcd' * 65536)
    # The parent starts at HEAP. Its child array pointer and count start at +12.
    put(data, HEAP, 'I', TABLES)
    put(data, HEAP + 12, 'II', 0 if count == 0 and seed % 2 else ENTRIES, count)
    # The parent destructor is in slot 0 and child release is in slot 5 (+20).
    put(data, TABLES, 'I', DESTROY)
    put(data, TABLES + 64, 'I', ALTERNATE_DESTROY)
    put(data, TABLES + 128 + 20, 'I', RELEASE)
    put(data, TABLES + 192 + 20, 'I', ALTERNATE_RELEASE)
    for i in range(32):
        put(data, CHILDREN + 16 * i, 'II', TABLES + 128 + (64 if i % 2 else 0), 0)
        child = 0 if rng.randrange(4) == 0 else CHILDREN + 16 * rng.randrange(32)
        put(data, ENTRIES + 12 * i, 'III', rng.getrandbits(32), rng.getrandbits(32), child)
    return bytes(data)


def cleanup(uc, start, data, seed, mutate):
    """Run cleanup and record which child releases precede the parent's destructor."""
    uc.mem_write(HEAP, data)
    uc.mem_write(STACK, b'\xcd' * 65536)
    trace = []
    release_count = 0

    def hook(machine, pc, size, user):
        nonlocal release_count
        this = machine.reg_read(UC_X86_REG_ECX)
        if pc in (RELEASE, ALTERNATE_RELEASE):
            trace.append(('release', pc, this))
            # Count repeated releases of the same child at +4.
            value, = words(machine, this + 4)
            machine.mem_write(this + 4, struct.pack('<I', value + 1))
            if mutate:
                # Cleanup saves the original array bounds before the loop.
                # Replace the array and parent vtable, then change a child
                # pointer in the original array to test what cleanup rereads.
                machine.mem_write(HEAP + 12, struct.pack('<II', HEAP + 8192, 0))
                machine.mem_write(HEAP, struct.pack('<I', TABLES + 64))
                release_count += 1
                index = min(release_count + 1, 31)
                replacement = 0 if seed % 3 == 0 else CHILDREN + 16 * ((seed + index) % 32)
                machine.mem_write(ENTRIES + 12 * index + 8, struct.pack('<I', replacement))
            argument_bytes = 0
        else:
            # The deleting destructor pops the four-byte flag passed by delete this.
            flag, = words(machine, machine.reg_read(UC_X86_REG_ESP) + 4)
            trace.append(('destroy', pc, this, flag))
            assert flag == 1 and this == HEAP
            machine.mem_write(HEAP + 8, struct.pack('<I', 0xfeed1234))
            argument_bytes = 4
        machine.reg_write(UC_X86_REG_EAX, 0xabcdef01)
        machine.reg_write(UC_X86_REG_ECX, 0x87654321)
        machine.reg_write(UC_X86_REG_EDX, 0x10203040)
        return_from_hook(machine, argument_bytes)

    hooks = [(target, hook) for target in (DESTROY, RELEASE, ALTERNATE_RELEASE, ALTERNATE_DESTROY)]
    run_call(uc, start, this=HEAP, hooks=hooks, instruction_budget=10000)
    assert trace[-1][0] == 'destroy'
    return bytes(uc.mem_read(HEAP, 65536)), trace


@pytest.mark.parametrize('mutate', [False, True])
def test_child_release_against_retail(solver_images, mutate):
    retail, compiled, symbols = solver_images
    entry = symbol(symbols, 'c_physlib_bounded_pair_agent::physlib_tree_agent_cleanup',
                   hint='rebuild the checker image with the release routine')
    for seed in range(96):
        data = child_array(seed)
        expected, retail_trace = cleanup(retail, 0x2e90b0, data, seed, mutate)
        actual, compiled_trace = cleanup(compiled, entry, data, seed, mutate)
        assert retail_trace == compiled_trace, (seed, mutate, [retail_trace, compiled_trace])
        assert actual == expected, (seed, mutate)
