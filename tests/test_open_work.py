"""Pytest checks for the claims filters in open_work and ready.

The fixtures use the Active claims table from issue #9. With --claims,
open_work excludes personal claims and ready excludes every claimed range.
Only open_work requires the option. See CONTRIBUTING.md for current work.
"""
import sys

import pytest

from matching import open_work
from matching import ready
from matching.open_work import claim_text, open_files, person_claims
from matching.ready import claim_rows, parse_claims

TABLE = """## Active claims

| Who | Retail range | What |
| --- | --- | --- |
| @someone | `0x1000`–`0x1fff` (#5, draft) | a person's claim |
| lane Z (maintainers, Codex) | `0x2000`–`0x2fff` (except `0x2800`) | a maintainer lane |

## Finished, not claimed
- `0x5000`–`0x5fff`
"""


def row(va, size, status, source):
    return {'va': '%08x' % va, 'size': str(size), 'status': status, 'source': source,
            'owner': 'game', 'calls': '', 'name': ''}


def test_claim_rows_keeps_who_and_holes():
    rows = claim_rows(TABLE)
    assert rows == [('@someone', [(0x1000, 0x1fff)]),
                    ('lane Z (maintainers, Codex)', [(0x2000, 0x27ff), (0x2801, 0x2fff)])]


def test_parse_claims_merges_adjacent_ranges_and_keeps_holes():
    """Merge adjacent claims across owners and leave the excluded address free."""
    assert parse_claims(TABLE) == [(0x1000, 0x27ff), (0x2801, 0x2fff)]


def test_person_claims_only():
    assert person_claims(TABLE) == [(0x1000, 0x1fff)]


def test_open_files_skips_persons_and_finished_files():
    rows = {
        0x1100: row(0x1100, 10, 'todo', 'src/a.cpp'),       # a person's claim
        0x2100: row(0x2100, 30, 'near', 'src/b.cpp'),       # maintainer lane: open
        0x2200: row(0x2200, 50, 'matched', 'src/b.cpp'),
        0x2300: row(0x2300, 20, 'matched', 'src/c.cpp'),    # all matched
        0x2400: row(0x2400, 5, 'todo', 'src/stubs/x.cpp'),  # stub file
        0x2500: row(0x2500, 8, 'todo', 'src/d.cpp'),
    }
    files = open_files(rows, person_claims(TABLE))
    assert [f[0] for f in files] == ['src/d.cpp', 'src/b.cpp']
    assert files[1][2] == 30


def test_open_files_leaves_out_disabled_drafts():
    rows = {
        0x100: row(0x100, 10, 'todo', 'src/a.cpp'),         # disabled draft
        0x200: row(0x200, 20, 'todo', 'src/b.cpp'),
        0x300: row(0x300, 30, 'todo', 'src/b.cpp'),         # disabled draft
    }
    files = open_files(rows, person_claims(TABLE), disabled={0x100, 0x300})
    assert [f[0] for f in files] == ['src/b.cpp']
    assert files[0][1] == [0x200]
    assert files[0][2] == 20


def test_claim_text_range_or_list():
    """Claim the whole range if the first and last addresses are at most
    0x2000 bytes apart. Otherwise list only the unmatched functions.
    """
    close_rows = {0x2100: row(0x2100, 30, 'near', 'src/b.cpp'),
                  0x2200: row(0x2200, 50, 'matched', 'src/b.cpp')}
    assert claim_text(close_rows, ('src/b.cpp', [0x2100, 0x2200], 30, None)) == \
        'Retail range claimed: `0x2100`-`0x2200` (src/b.cpp)'
    distant_rows = {0x2100: row(0x2100, 30, 'near', 'src/b.cpp'),
                    0x9000: row(0x9000, 50, 'matched', 'src/b.cpp')}
    assert claim_text(distant_rows, ('src/b.cpp', [0x2100, 0x9000], 30, None)) == \
        'Retail range claimed: `0x2100` (the unmatched functions of src/b.cpp)'


@pytest.mark.parametrize('command', [open_work, ready], ids=['open_work', 'ready'])
def test_cli_accepts_powershell_redirected_claims(command, tmp_path, monkeypatch, capsys):
    rows = {0x1100: row(0x1100, 8, 'todo', 'src/claimed.cpp'),
            0x2100: row(0x2100, 10, 'todo', 'src/open.cpp'),
            0x1150: row(0x1150, 8, 'todo', ''),
            0x4000: row(0x4000, 10, 'todo', '')}
    rows[0x4000]['calls'] = '00004010'
    rows[0x4010] = dict(row(0x4010, 8, 'todo', ''), calls='00004000')
    monkeypatch.setattr(command, 'read_rows', lambda path: rows)
    monkeypatch.setattr(command, 'disabled_addresses', set)
    path = tmp_path / 'claims.md'
    monkeypatch.setattr(sys, 'argv', [command.__name__, '--claims', str(path)])

    path.write_bytes(TABLE.encode('utf-8'))
    command.main()
    expected = capsys.readouterr().out
    assert '00004000' in expected
    assert '00001150' not in expected
    if command is open_work:
        assert '00004010' in expected and 'recursive group' in expected and 'every callee done' not in expected
        assert 'src/open.cpp' in expected
        assert 'src/claimed.cpp' not in expected

    # Windows PowerShell 5 writes UTF-16LE with a BOM when redirecting gh's output.
    path.write_bytes(b'\xff\xfe' + TABLE.replace('\n', '\r\n').encode('utf-16-le'))
    command.main()
    assert capsys.readouterr().out == expected
