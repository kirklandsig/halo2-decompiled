"""Pytest checks for permute.py option validation and source writes.

Call cli.main with simulated search results and inspect the temporary source
file to see which variants the command writes.
"""
import sys

import pytest

import build
from matching.permute import cli, search
from permute_samples import marker


def test_unmatched_callees_ignores_a_self_call(monkeypatch):
    """Once a recursive function matches retail, its self-call matches too.
    Other decompiled callees can still prevent an automatic write.
    """
    rows = {0x100: {'calls': '00000200 00000100 00000300'},
            0x200: {'status': 'near'},
            0x300: {'status': 'matched'}}
    monkeypatch.setattr(cli, 'read_rows', lambda path: rows)
    monkeypatch.setattr(build, 'marked_sources',
                        lambda root: [marker(0x100, 'src/a.cpp'), marker(0x200, 'src/b.cpp'),
                                      marker(0x300, 'src/c.cpp')])
    assert cli.unmatched_callees(0x100) == [0x200]


def run_main(monkeypatch, tmp_path, best, *flags, callees='matched'):
    """Run the CLI with flags and return the resulting text of f.cpp.

    The original scores 2. The variant's full-build score is best, with 0
    indicating a match before the final address checks. Function 0x1234 calls decompiled function
    0x2000, whose status is callees, and library function 0x3000.
    """
    result = search.Result(2, best, 'variant', 'original', 5, 1.0, fast_baseline=2, fast_best=best)
    monkeypatch.setattr(cli, 'run_fast', lambda *a, **k: result)
    monkeypatch.setattr(cli, 'run', lambda *a, **k: result)
    monkeypatch.setattr(cli, 'ROOT', str(tmp_path))
    monkeypatch.setattr(build, 'marked_sources', lambda *a: [marker(0x1234, 'f.cpp'), marker(0x2000, 'g.cpp')])
    monkeypatch.setattr(cli, 'read_rows', lambda path: {0x1234: {'calls': '00002000 00003000', 'status': 'near'},
                                                            0x2000: {'calls': '', 'status': callees},
                                                            0x3000: {'calls': '', 'status': 'todo'}})
    (tmp_path / 'f.cpp').write_text('original')
    monkeypatch.setattr(sys, 'argv', ['tools/matching/permute.py', '0x1234', *flags])
    with pytest.raises(SystemExit):
        cli.main()
    return (tmp_path / 'f.cpp').read_text()


def test_write_only_match_writes_an_exact_match(monkeypatch, tmp_path):
    assert run_main(monkeypatch, tmp_path, 0, '--fast', '--anneal', '--write-only-match') == 'variant'
    assert run_main(monkeypatch, tmp_path, 0, '--write-only-match') == 'variant'


def test_write_only_match_leaves_a_match_that_calls_unmatched_code(monkeypatch, tmp_path, capsys):
    """A caller can match retail byte for byte while an unmatched callee
    expects its arguments in different registers.
    """
    assert run_main(monkeypatch, tmp_path, 0, '--fast', '--write-only-match', callees='todo') == 'original'
    assert 'not written: it calls 0x2000, which do not match retail yet' in capsys.readouterr().out
    # --write accepts an improvement even when a callee remains unmatched.
    assert run_main(monkeypatch, tmp_path, 1, '--fast', '--write', callees='todo') == 'variant'


def test_write_only_match_leaves_a_merely_better_variant(monkeypatch, tmp_path, capsys):
    assert run_main(monkeypatch, tmp_path, 1, '--fast', '--write-only-match') == 'original'
    assert 'not written' in capsys.readouterr().out


def test_write_saves_an_unmatched_improvement(monkeypatch, tmp_path):
    assert run_main(monkeypatch, tmp_path, 1, '--fast', '--write') == 'variant'


BATCH_ERROR = '--batch needs a positive count of variants and either --fast or --check-mutations'


@pytest.mark.parametrize('flags, message', [
    (['--write', '--write-only-match'], 'not allowed with'),
    (['--anneal'], '--anneal needs --fast'),
    (['--jobs', '2'], '--jobs takes a positive count, and needs --fast'),
    (['--batch', '8'], BATCH_ERROR),
    (['--fast', '--batch', '0'], BATCH_ERROR),
])
def test_option_conflicts(monkeypatch, capsys, flags, message):
    monkeypatch.setattr(sys, 'argv', ['tools/matching/permute.py', '0x1234', *flags])
    with pytest.raises(SystemExit) as error:
        cli.main()
    assert error.value.code == 2
    assert message in capsys.readouterr().err.split('error:')[-1]


@pytest.mark.parametrize('mode', ['--fast', '--check-mutations'])
def test_batch_accepts_either_mode(monkeypatch, mode):
    monkeypatch.setattr(sys, 'argv', ['permute.py', '1000', mode, '--batch', '8'])
    assert cli.parse_args().batch == 8
