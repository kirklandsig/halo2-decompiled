"""Test how the source probes report compiler errors and timeouts.

Run pytest tests/test_probes.py. frame_probe limits diagnostics to 110
characters and flag_sweep to 120.
"""
from matching import probes


def test_failure_reads_a_compiler_error():
    assert 'error C' in probes.failure('x.cpp(1) : error C2059: syntax error\n', 110)


def test_error_limits_and_timeout():
    diagnostic = 'error C' + 'x' * 150
    assert probes.failure(diagnostic, 110) == diagnostic[:110]
    assert probes.failure(diagnostic, 120) == diagnostic[:120]
    assert probes.failure(None, 110) == 'timed out'
