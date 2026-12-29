"""Check the order in which physlib_start_up replaces the memory, output and error
services and whether it skips a second start.
"""
import random
import struct

import pytest
pytest.importorskip('unicorn')
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_ECX, UC_X86_REG_EIP, UC_X86_REG_ESP
from test_constraint_families import words, return_from_hook
from test_contact_lifecycle import clobber
from test_solver_rows import HEAP, STOP, code_hooks, run_call, symbol as address, solver_images  # noqa: F401

ALLOCATOR, OLD_ALLOCATOR, OLD_SERVICE, TABLE, FINAL = [HEAP + n for n in (0x1000, 0x1200, 0x1400, 0x2000, 0x3000)]
ALLOCATE, DELETE, FINISH = STOP + 0x100, STOP + 0x110, STOP + 0x120

STARTED = 0x48014c
GLOBAL_NAMES = {
    0x480118: 'g_physlib_memory_allocator',
    0x480148: 'g_physlib_startup_service',
    STARTED: 'g_physlib_started',
    0x480178: 'g_physlib_error_handler',
    0x48017c: 'g_physlib_output_streams',
    0x480180: 'g_physlib_stream_factory',
}


def service_case(seed):
    rng = random.Random(seed)
    data = bytearray(rng.randbytes(65536))

    def put(va, fmt, *values):
        struct.pack_into('<' + fmt, data, va - HEAP, *values)

    put(ALLOCATOR, 'I', TABLE)
    put(OLD_ALLOCATOR, 'II', TABLE, 1 + seed % 2)
    put(TABLE, 'I', DELETE)
    put(TABLE + 0x10, 'I', ALLOCATE)
    put(TABLE + 0x20, 'I', DELETE)
    put(FINAL, 'I', TABLE + 0x100)
    put(TABLE + 0x104, 'I', FINISH)
    for i in range(3):
        put(OLD_SERVICE + 0x100 * i, 'IHH', TABLE, 8, 1 + (seed >> i & 1))
    guard = [0, 0, 0, 1, 2, 255][seed % 6]
    return data, guard


def install_old_services(uc, globals_, data, seed, guard):
    uc.mem_write(HEAP, bytes(data))
    for va, value in [(0x480118, OLD_ALLOCATOR if seed & 4 else 0), (0x480148, FINAL),
                      (0x480178, OLD_SERVICE if seed & 8 else 0),
                      (0x48017c, OLD_SERVICE + 0x100 if seed & 16 else 0),
                      (0x480180, OLD_SERVICE + 0x200 if seed & 32 else 0)]:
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
        calls.append(('registry', *(words(machine, globals_[v])[0] for v in (0x480180, 0x48017c, 0x480178))))
        return_from_hook(machine)

    def finish(machine, va, size, user):
        calls.append(('finish', machine.reg_read(UC_X86_REG_ECX), bytes(machine.mem_read(globals_[STARTED], 1))))
        machine.mem_write(globals_[STARTED], b'\x80')
        return_from_hook(machine)

    def stream_pair(machine, va, size, user):
        block = machine.reg_read(UC_X86_REG_ECX)
        calls.append(('stream_pair', block))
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
    sp, saved = run_call(uc, entry, hooks=hooks)
    assert uc.reg_read(UC_X86_REG_EAX) == 0
    return sp, saved


def check_service_methods(uc, symbols, original, globals_, seed, calls, sp, saved):
    factory, = words(uc, globals_[0x480180])
    handler, = words(uc, globals_[0x480178])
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
        uc.mem_write(sp, struct.pack('<' + 'I' * (1 + len(args)), STOP, *args))
        uc.reg_write(UC_X86_REG_ESP, sp)
        uc.reg_write(UC_X86_REG_ECX, receiver)
        with code_hooks(uc, [(target, operation)]):
            uc.emu_start(entry, STOP, count=1000)
        assert uc.reg_read(UC_X86_REG_EIP) == STOP
        assert uc.reg_read(UC_X86_REG_ESP) == sp + 4 * (1 + len(args))
        assert uc.reg_read(UC_X86_REG_EAX) == HEAP + 0x8000
        assert all(uc.reg_read(reg) == 0x12345678 for reg in saved)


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
            sp, saved = start_physics(uc, original, symbols, hooks)
            if guard == 0:
                check_service_methods(uc, symbols, original, globals_, seed, calls, sp, saved)
            result, state = service_snapshot(uc, symbols, original, globals_)
            results.append((result, calls, allocations, state))
        assert results[0] == results[1], (real_streams, seed)
        assert bool(results[0][1]) == (guard == 0)
