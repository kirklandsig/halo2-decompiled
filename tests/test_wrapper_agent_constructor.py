"""Check how c_physlib_wrapper_agent selects a handler to create a child agent
for the inner shape. The wrapper forwards five calls to the returned child,
including update_filter.

Run pytest tests/test_wrapper_agent_constructor.py with Unicorn and the
solver_images fixture. Shape callbacks change the inputs during construction
so the test can distinguish saved values from values read on later calls.
"""
import random
import struct

import pytest
pytest.importorskip('unicorn')
from unicorn import UC_HOOK_CODE, UcError
from unicorn import x86_const as r
from test_constraint_families import put, words, return_from_hook
from test_contact_lifecycle import clobber
from test_solver_rows import HEAP, X87_PRECISIONS, STACK, STOP, run_call, solver_images  # noqa: F401

OBJECT, A, B, WRAPPER, INNER, OTHER, INNER2 = [HEAP + x for x in (0, 0x100, 0x140, 0x200, 0x240, 0x280, 0x2c0)]
INPUT, TABLES, CHILD, MANAGER, OUTPUT, START_OUTPUT = [HEAP + x for x in (0x300, 0x400, 0x800, 0x900, 0xc00, 0xc40)]
DISPATCH, ALTERNATE, HANDLERS = HEAP + 0x2000, HEAP + 0x6000, STOP + 0x1000
CALLBACKS = tuple(STOP + offset for offset in range(0x10, 0x70, 0x10))
SHAPE_TYPE, PENETRATIONS, CLOSEST_POINTS, LINEAR_CAST, PROCESS_COLLISION, UPDATE_FILTER = CALLBACKS
CONSTRUCTOR, WRAPPER_LINEAR_CAST, WRAPPER_UPDATE_FILTER = 0x2e63a0, 0x2e65d0, 0x2e6740
TARGETS = {
    CONSTRUCTOR: 'c_physlib_wrapper_agent::c_physlib_wrapper_agent',
    0x2e6450: 'c_physlib_wrapper_agent::get_penetrations',
    0x2e6510: 'c_physlib_wrapper_agent::get_closest_points',
    WRAPPER_LINEAR_CAST: 'c_physlib_wrapper_agent::linear_cast',
    0x2e6690: 'c_physlib_wrapper_agent::process_collision',
    WRAPPER_UPDATE_FILTER: 'c_physlib_wrapper_agent::update_filter',
}


def entries(symbols):
    """Map retail addresses to compiled addresses. Select the constructor
    that takes pointers to child query bodies.
    """
    result = {}
    for va, name in TARGETS.items():
        found = {s.va for s in symbols.find(name) if va != CONSTRUCTOR or 'PBUs_physlib_child_query_body@@' in s.name}
        assert len(found) == 1, (name, found)
        result[va] = found.pop()
    return result


def wrapper_case(seed):
    rng = random.Random(seed)
    data = bytearray(b'\xcd' * 65536)

    # OBJECT + 4 holds the allocation size and reference count.
    put(data, OBJECT + 4, 'HH', 16 + seed, 1 + seed * 13)
    key = rng.getrandbits(32)
    # Each query body holds shape, key, placement and parent. WRAPPER + 12 holds the inner child shape.
    put(data, A, '4I', WRAPPER, key, HEAP + 0x1000, 0)
    put(data, B, '4I', OTHER, rng.getrandbits(32), HEAP + (0x1000 if seed % 2 else 0x1100), A)
    put(data, WRAPPER + 12, 'I', INNER)
    put(data, INPUT, 'I', DISPATCH)
    # Shape type() occupies slot 5. The child agent's vtable starts
    # 64 bytes after the shape vtable.
    put(data, TABLES + 20, 'I', SHAPE_TYPE)
    for i, shape in enumerate((WRAPPER, INNER, OTHER, INNER2)):
        put(data, shape, '2I', TABLES, (seed + i * 7) % 32)
    put(data, CHILD, 'I', TABLES + 64)
    for i, callback in [(1, PENETRATIONS), (2, CLOSEST_POINTS), (3, LINEAR_CAST),
                        (4, PROCESS_COLLISION), (7, UPDATE_FILTER)]:
        put(data, TABLES + 64 + i * 4, 'I', callback)
    put(data, OUTPUT, 'I', 0)
    # Each dispatcher has a 32-by-32 create table at offset 0x18c.
    # Give every shape pair a distinct handler address in each 4096-byte block.
    for table_index, table in enumerate((DISPATCH, ALTERNATE)):
        for pair in range(1024):
            put(data, table + 0x18c + pair * 4, 'I', HANDLERS + 4096 * table_index + 4 * pair)
    other = A if seed % 5 == 0 else B
    child_result = 0 if seed % 8 == 0 else CHILD
    return data, key, other, child_result


def load_wrapper_case(uc, data):
    try:
        uc.mem_map(HANDLERS, 8192)
    except UcError:
        # The handler pages stay mapped between seeds.
        pass
    uc.mem_write(HANDLERS, b'\xc3' * 8192)
    uc.mem_write(HEAP, bytes(data))


def wrapper_callback(trace, seed, key, other, child_result):
    def hook(machine, pc, size, unused):
        """Emulate shape type queries, agent creation and child calls.

        The creation handler uses __cdecl. Child methods pop their
        own arguments, so cleanup counts the extra bytes to remove.
        """
        if pc not in CALLBACKS and not HANDLERS <= pc < HANDLERS + 8192:
            return
        sp = machine.reg_read(r.UC_X86_REG_ESP)
        this = machine.reg_read(r.UC_X86_REG_ECX)
        result, cleanup = 0xabcdef01, 0
        if pc == SHAPE_TYPE:
            result = words(machine, this + 4)[0]
            trace.append(('type', this, result))
            if seed % 2:
                # Creation must use the original child body and dispatcher.
                # Forwarded calls must rebuild the body from the changed inputs.
                machine.mem_write(A + 4, struct.pack('<2I', seed, HEAP + 0x1200))
                machine.mem_write(WRAPPER + 12, struct.pack('<I', INNER2))
                machine.mem_write(INPUT, struct.pack('<I', ALTERNATE))
        elif HANDLERS <= pc < HANDLERS + 8192:
            body, b, query_input, manager = words(machine, sp + 4, 4)
            assert (b, query_input, manager) == (other, INPUT, MANAGER)
            body_data = words(machine, body, 4)
            assert body_data == (INNER, key, HEAP + 0x1000, A)
            other_shape, = words(machine, other)
            first, = words(machine, INNER + 4)
            second, = words(machine, other_shape + 4)
            assert pc == HANDLERS + 4 * (32 * first + second)
            trace.append(('create', body_data, words(machine, other, 4), words(machine, INPUT)[0]))
            result = child_result
        else:
            assert this == CHILD
            # linear_cast takes a second collector. update_filter takes none.
            arg_count = 5 if pc == LINEAR_CAST else 3 if pc == UPDATE_FILTER else 4
            args = words(machine, sp + 4, arg_count)
            assert args[1:3] == (other, INPUT)
            shape, = words(machine, WRAPPER + 12)
            current_key, placement = words(machine, A + 4, 2)
            assert words(machine, args[0], 4) == (shape, current_key, placement, A)
            if arg_count >= 4:
                assert args[3] == OUTPUT
            if arg_count == 5:
                assert args[4] == (START_OUTPUT if seed % 3 else 0)
            trace.append(('query', pc, words(machine, args[0], 4), words(machine, other, 4), args[3:]))
            machine.mem_write(OUTPUT, struct.pack('<I', words(machine, OUTPUT)[0] + 1))
            cleanup = arg_count * 4
        machine.reg_write(r.UC_X86_REG_EAX, result)
        clobber(machine)
        return_from_hook(machine, cleanup)

    return hook


def call_wrapper(uc, starts, va, other, seed, precision, vtable, child_result):
    args = [A, other, INPUT]
    if va == CONSTRUCTOR:
        args.append(MANAGER)
    elif va != WRAPPER_UPDATE_FILTER:
        args.append(OUTPUT)
    if va == WRAPPER_LINEAR_CAST:
        args.append(START_OUTPUT if seed % 3 else 0)
    uc.mem_write(STACK, b'\xcd' * 65536)
    run_call(uc, starts[va], args, this=OBJECT, precision=precision, instruction_budget=10000)
    assert uc.reg_read(r.UC_X86_REG_FPCW) == precision
    assert words(uc, OBJECT)[0] == vtable
    if va == CONSTRUCTOR:
        assert uc.reg_read(r.UC_X86_REG_EAX) == OBJECT
        # Offsets 8 and 12 in the wrapper agent hold contact_manager and the child agent.
        assert words(uc, OBJECT + 8, 2) == (MANAGER, child_result)


@pytest.mark.parametrize('precision', X87_PRECISIONS)
def test_wrapper_constructor_and_forwarding(solver_images, precision):
    retail, compiled, symbols = solver_images
    compiled_entries = entries(symbols)
    compiled_table = next(s.va for s in symbols.symbols if s.name == '??_7c_physlib_wrapper_agent@@6B@')
    for seed in range(96):
        data, key, other, child_result = wrapper_case(seed)
        results = []
        for uc, starts, vtable in [(retail, {v: v for v in TARGETS}, 0x412988),
                                    (compiled, compiled_entries, compiled_table)]:
            load_wrapper_case(uc, data)
            trace = []

            hook = wrapper_callback(trace, seed, key, other, child_result)
            handle = uc.hook_add(UC_HOOK_CODE, hook)
            try:
                targets = TARGETS if child_result else (CONSTRUCTOR,)
                for va in targets:
                    call_wrapper(uc, starts, va, other, seed, precision, vtable, child_result)
                assert words(uc, OUTPUT)[0] == (5 if child_result else 0)
                result = bytearray(uc.mem_read(HEAP, 65536))
                # Each image has its own vtable address. Compare the remaining
                # heap bytes after checking that address separately.
                struct.pack_into('<I', result, 0, 0)
                results.append((bytes(result), trace))
            finally:
                uc.hook_del(handle)
        assert results[0] == results[1], (seed, precision)
