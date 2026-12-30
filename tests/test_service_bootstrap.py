"""Compare retail and compiled physlib_start_up in Unicorn.

Check the order in which startup replaces the memory allocator, stream factory,
output streams and error handler, whether it skips a second start, and whether
the installed factory and error handler vtable slots dispatch to the expected
methods.
"""
import random
import struct

import pytest
pytest.importorskip('unicorn')
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_ECX, UC_X86_REG_ESP
from test_constraint_families import put, words, return_from_hook
from test_contact_lifecycle import clobber
from test_solver_rows import HEAP, STOP, run_call, symbol as address, solver_images  # noqa: F401

ALLOCATOR, OLD_ALLOCATOR, OLD_SERVICE, TABLE, FINAL = [HEAP + n for n in (0x1000, 0x1200, 0x1400, 0x2000, 0x3000)]
ALLOCATE, DELETE, FINISH = STOP + 0x100, STOP + 0x110, STOP + 0x120

MEMORY_ALLOCATOR = 0x480118
STARTUP_SERVICE = 0x480148
ERROR_HANDLER = 0x480178
OUTPUT_STREAMS = 0x48017c
STREAM_FACTORY = 0x480180
STARTED = 0x48014c
GLOBAL_NAMES = {
    MEMORY_ALLOCATOR: 'g_physlib_memory_allocator',
    STARTUP_SERVICE: 'g_physlib_startup_service',
    STARTED: 'g_physlib_started',
    ERROR_HANDLER: 'g_physlib_error_handler',
    OUTPUT_STREAMS: 'g_physlib_output_streams',
    STREAM_FACTORY: 'g_physlib_stream_factory',
}


def service_case(seed):
    rng = random.Random(seed)
    data = bytearray(rng.randbytes(65536))

    # Allocators hold a vtable and 32-bit reference count. In TABLE, slot 0 is the
    # service deleting destructor, slot 4 (+0x10) is allocate_block and slot 8 (+0x20)
    # is the allocator deleting destructor. FINAL uses TABLE + 0x100 with initialize at slot 1 (+0x104).
    put(data, ALLOCATOR, 'I', TABLE)
    put(data, OLD_ALLOCATOR, 'II', TABLE, 1 + seed % 2)
    put(data, TABLE, 'I', DELETE)
    put(data, TABLE + 0x10, 'I', ALLOCATE)
    put(data, TABLE + 0x20, 'I', DELETE)
    put(data, FINAL, 'I', TABLE + 0x100)
    put(data, TABLE + 0x104, 'I', FINISH)
    # Each old service has a vtable, an 8-byte block size and a 16-bit reference count.
    for i in range(3):
        put(data, OLD_SERVICE + 0x100 * i, 'IHH', TABLE, 8, 1 + (seed >> i & 1))
    guard = [0, 0, 0, 1, 2, 255][seed % 6]
    return data, guard


def install_old_services(uc, globals_, data, seed, guard):
    uc.mem_write(HEAP, bytes(data))
    for va, value in [(MEMORY_ALLOCATOR, OLD_ALLOCATOR if seed & 4 else 0), (STARTUP_SERVICE, FINAL),
                      (ERROR_HANDLER, OLD_SERVICE if seed & 8 else 0),
                      (OUTPUT_STREAMS, OLD_SERVICE + 0x100 if seed & 16 else 0),
                      (STREAM_FACTORY, OLD_SERVICE + 0x200 if seed & 32 else 0)]:
        uc.mem_write(globals_[va], struct.pack('<I', value))
    uc.mem_write(globals_[STARTED], bytes([guard]))


def service_hooks(symbols, original, globals_, seed, real_streams, calls, allocations):
    def acquire(machine, va, size, user):
        calls.append(('acquire',))
        machine.reg_write(UC_X86_REG_EAX, ALLOCATOR)
        return_from_hook(machine)

    def allocate(machine, va, size, user):
        length, tag = words(machine, machine.reg_read(UC_X86_REG_ESP) + 4, 2)
        assert machine.reg_read(UC_X86_REG_ECX) == ALLOCATOR
        block = HEAP + 0x4000 + 0x100 * len(allocations)
        allocations.append((block, length, tag))
        calls.append(('allocate', length, tag))
        machine.reg_write(UC_X86_REG_EAX, block)
        clobber(machine)
        return_from_hook(machine, 8)

    def deleting(machine, va, size, user):
        calls.append(('delete', machine.reg_read(UC_X86_REG_ECX),
                      words(machine, machine.reg_read(UC_X86_REG_ESP) + 4)[0]))
        return_from_hook(machine, 4)

    def is_cache_resident(machine, va, size, user):
        calls.append(('cache_check', words(machine, machine.reg_read(UC_X86_REG_ESP) + 4)[0]))
        machine.reg_write(UC_X86_REG_EAX, seed % 3 == 0)
        return_from_hook(machine)

    def registry(machine, va, size, user):
        calls.append(('registry', *(words(machine, globals_[v])[0] for v in (STREAM_FACTORY, OUTPUT_STREAMS, ERROR_HANDLER))))
        return_from_hook(machine)

    def finish(machine, va, size, user):
        calls.append(('finish', machine.reg_read(UC_X86_REG_ECX), bytes(machine.mem_read(globals_[STARTED], 1))))
        # Use a marker distinct from the 1 that startup should write afterward.
        machine.mem_write(globals_[STARTED], b'\x80')
        return_from_hook(machine)

    def stream_pair(machine, va, size, user):
        block = machine.reg_read(UC_X86_REG_ECX)
        calls.append(('stream_pair', block))
        # Fill the two 12-byte text streams after the 8-byte reference header.
        machine.mem_write(block + 8, b'\x5a' * 24)
        machine.reg_write(UC_X86_REG_EAX, block)
        return_from_hook(machine)

    hooks = [(0x1473b0 if original else address(symbols, 'physlib_get_game_allocator'), acquire),
             (ALLOCATE, allocate), (DELETE, deleting), (FINISH, finish),
             (0x279740 if original else address(symbols, 'physlib_object_is_cache_resident'), is_cache_resident),
             (0x2d7ca0 if original else address(symbols, 'physlib_registered_services_create'), registry)]
    if not real_streams:
        hooks.append((0x2d7570 if original else address(symbols, 'c_physlib_standard_streams::c_physlib_standard_streams'), stream_pair))
    return hooks


def start_physics(uc, original, symbols, hooks):
    entry = 0x2d8780 if original else address(symbols, 'physlib_start_up')
    run_call(uc, entry, hooks=hooks)
    assert uc.reg_read(UC_X86_REG_EAX) == 0


def check_service_methods(uc, symbols, original, globals_, seed, calls):
    factory, = words(uc, globals_[STREAM_FACTORY])
    handler, = words(uc, globals_[ERROR_HANDLER])
    dispatches = [
        (factory, 1, 0x2d76f0, 'c_physlib_file_stream_factory::open', [2]),
        (factory, 2, 0x2d7750, 'c_physlib_file_stream_factory::open_reader', [HEAP + 0x8000]),
        (factory, 3, 0x2d79c0, 'c_physlib_file_stream_factory::open_writer', [HEAP + 0x8000]),
        (handler, 6, 0x2d8640, 'c_physlib_default_error_handler::silence_location', [HEAP + 0x8000, seed]),
        (handler, 9, 0x2d86a0, 'c_physlib_default_error_handler::unsilence_location', [HEAP + 0x8000, seed]),
        (handler, 13, 0x2d7f70, 'c_physlib_default_error_handler::file_name', [HEAP + 0x8000]),
    ]
    for receiver, slot, retail_target, name, args in dispatches:
        def operation(machine, va, size, user):
            received = words(machine, machine.reg_read(UC_X86_REG_ESP) + 4, len(args))
            assert machine.reg_read(UC_X86_REG_ECX) == receiver and received == tuple(args)
            calls.append(('slot', receiver, slot, received))
            machine.reg_write(UC_X86_REG_EAX, HEAP + 0x8000)
            clobber(machine)
            return_from_hook(machine, len(args) * 4)

        target = retail_target if original else address(symbols, name)
        table, = words(uc, receiver)
        entry, = words(uc, table + 4 * slot)
        run_call(uc, entry, args, this=receiver, hooks=[(target, operation)], instruction_budget=1000)
        assert uc.reg_read(UC_X86_REG_EAX) == HEAP + 0x8000


def service_snapshot(uc, symbols, original, globals_):
    result = bytearray(uc.mem_read(HEAP, 65536))
    if not original:
        tables = {'c_physlib_file_stream_factory': 0x411d2c, 'c_physlib_standard_streams': 0x411d20,
                  'c_physlib_debug_writer': 0x411d3c, 'c_physlib_default_error_handler': 0x411da4,
                  'c_physlib_text_stream': 0x411e2c}
        remap = {s.va: value for name, value in tables.items() for s in symbols.symbols if s.name.startswith('??_7' + name + '@@')}
        for offset in range(0, len(result), 4):
            value, = struct.unpack_from('<I', result, offset)
            if value in remap:
                struct.pack_into('<I', result, offset, remap[value])
    state = [bytes(uc.mem_read(globals_[va], 1 if va == STARTED else 4)) for va in GLOBAL_NAMES]
    return result, state


@pytest.mark.parametrize('real_streams', [False, True])
def test_service_bootstrap(solver_images, real_streams):
    retail, compiled, symbols = solver_images
    for seed in range(96):
        data, guard = service_case(seed)
        results = []
        for uc, original in [(retail, True), (compiled, False)]:
            globals_ = {va: va if original else address(symbols, name) for va, name in GLOBAL_NAMES.items()}
            install_old_services(uc, globals_, data, seed, guard)
            calls, allocations = [], []
            hooks = service_hooks(symbols, original, globals_, seed, real_streams, calls, allocations)
            start_physics(uc, original, symbols, hooks)
            if guard == 0:
                check_service_methods(uc, symbols, original, globals_, seed, calls)
            result, state = service_snapshot(uc, symbols, original, globals_)
            results.append((result, calls, allocations, state))
        assert results[0] == results[1], (real_streams, seed)
        assert bool(results[0][1]) == (guard == 0)
