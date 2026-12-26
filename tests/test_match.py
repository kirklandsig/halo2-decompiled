"""Pytest checks match.compare on hand-written x86 instructions without linking an image."""
from matching import match


def test_compare_ignores_external_call_displacements(capsys):
    ours = match.function(lambda va, size: bytes.fromhex('e8 10000000 c3'), 0x1000)
    retail = match.function(lambda va, size: bytes.fromhex('e8 20000000 c3'), 0x2000)
    assert match.compare('f', ours, retail, set())
    assert capsys.readouterr().out == 'MATCH  f (2 instructions, retail 2)\n'


def test_compare_reports_changed_opcode(capsys):
    ours = match.function(lambda va, size: bytes.fromhex('90 c3'), 0x1000)
    retail = match.function(lambda va, size: bytes.fromhex('50 c3'), 0x2000)
    assert not match.compare('f', ours, retail, set())
    output = capsys.readouterr().out
    assert 'DIFF   f (2 instructions, retail 2)' in output
    assert '!! nop' in output and '| push eax' in output
