"""Compare retail and compiled physlib_solver_execute_constraints in Unicorn with
its real startup hash and validation gate.

Check both an accepted hash and a mismatched hash across x87 precision modes,
verifying the return value, validation flag, error report and heap outputs.
"""
import math
import random
import struct

import pytest

pytest.importorskip('unicorn')
from test_solver_rows import HEAP, OPS, X87_PRECISIONS, solver_images  # noqa: F401
from test_solver_dispatch import (
    STEP, IMPULSES, address, execute, float_outputs, return_from_hook, solver_case,
)
from test_solver_validation import execute as execute_hash


EXPECTED_HASH, TEXT_POINTER, SALT_BUFFER, ACCEPTED_FLAG = 0x445470, 0x46fbf0, 0x415448, 0x480c60


@pytest.mark.parametrize('precision', X87_PRECISIONS)
@pytest.mark.parametrize('accepted', [False, True])
def test_solver_with_real_validation(solver_images, accepted, precision):
    retail, compiled, symbols = solver_images
    globals_ = [EXPECTED_HASH, TEXT_POINTER, SALT_BUFFER, ACCEPTED_FLAG]
    mapped = {va: address(symbols, 'g_' + hex(va)[2:]) for va in globals_}
    solver = address(symbols, 'physlib_solver_execute_constraints')
    hash_entry = address(symbols, 'physlib_solver_startup_value_from_text')
    notice = address(symbols, 'physlib_report_error_message')
    for seed in range(32):
        data = solver_case(12, seed if seed % 7 else seed + 1)
        rng = random.Random(seed)
        text = b'synthetic solver validation ' + str(seed).encode() + b'\0'
        data[0xe000:0xe000 + len(text)] = text
        salt = bytes(rng.randrange(1, 128) for _ in range(63)) + b'\0'
        snapshots = []
        for uc, target, hash_, warning, addresses in [
                (retail, 0x31c940, 0x31c540, 0x2d97d0, {va: va for va in globals_}),
                (compiled, solver, hash_entry, notice, mapped)]:
            uc.mem_write(HEAP, bytes(data))
            uc.mem_write(addresses[SALT_BUFFER], salt)
            uc.mem_write(addresses[TEXT_POINTER], struct.pack('<I', HEAP + 0xe000))
            uc.mem_write(addresses[ACCEPTED_FLAG], b'\0')
            digest = execute_hash(uc, hash_, [HEAP + 0xe000])
            if uc is retail:
                expected_hash = digest if accepted else digest ^ 1
                assert expected_hash != 0
            uc.mem_write(addresses[EXPECTED_HASH], struct.pack('<I', expected_hash))
            notices = []

            def failure(machine, address_, size_, _):
                notices.append(1)
                return_from_hook(machine)

            result = execute(uc, target, data, [STEP, OPS, HEAP, IMPULSES],
                             hooks=[(warning, failure)], precision=precision)
            assert result[1] == int(accepted)
            assert bytes(uc.mem_read(addresses[ACCEPTED_FLAG], 1)) == bytes([accepted])
            assert notices == ([] if accepted else [1])
            snapshots.append(result[0])
        expected, actual = snapshots
        if not accepted:
            assert expected == actual == data
            continue
        outputs = float_outputs(data)
        for offset in range(0, len(data), 4):
            retail_bytes, compiled_bytes = expected[offset:offset + 4], actual[offset:offset + 4]
            if retail_bytes == compiled_bytes:
                continue
            retail_float, = struct.unpack('<f', retail_bytes)
            compiled_float, = struct.unpack('<f', compiled_bytes)
            close = math.isclose(retail_float, compiled_float, rel_tol=2e-5, abs_tol=2e-6)
            both_nan = math.isnan(retail_float) and math.isnan(compiled_float)
            assert offset in outputs and (close or both_nan), (
                seed, precision, hex(offset), retail_float, compiled_float)
