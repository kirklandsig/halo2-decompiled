"""Test check.py --compare-reports offline with synthetic and checker-generated rows.

Run pytest tests/test_check_reports.py from the repository root.
"""
import json
import sys
from types import SimpleNamespace

import pytest

import check
from linkmap import LinkMap
from standins import Marked


def row(status='matched', **fields):
    """Start with an eight-byte match and override only the supplied fields, even for 'todo'."""
    return dict({'status': status, 'ours': 8, 'size': 8, 'first_difference': None, 'score': 0}, **fields)


def save(path, data):
    """Write a JSON report and return its path as a command-line argument."""
    path.write_text(json.dumps(data), encoding='utf-8')
    return str(path)


def run(monkeypatch, *args):
    """Run check.py in this process and return the exit code from SystemExit."""
    monkeypatch.setattr(sys, 'argv', ['check.py', *args])
    with pytest.raises(SystemExit) as result:
        check.main()
    return result.value.code


def test_compare_reports_complete_output(tmp_path, monkeypatch, capsys):
    before = save(tmp_path / 'before.json', {
        '20': row('todo', score=None, ours=0, size=12, first_difference=0),
        '10': row('todo', score=None, ours=0, size=16, first_difference=0),
        'A': row(), '80': row(name='old', source='src/a.cpp'),
    })
    after = save(tmp_path / 'after.json', {
        '100': row(), '80': row(name='renamed', source='src/b.cpp'),
        '10': row('todo', score=5, ours=18, size=20, first_difference=2),
        '0000000a': row('near', score=1, first_difference=4),
    })
    for flags, code in [((), 0), (('--exit-on-loss',), 1)]:
        assert run(monkeypatch, '--compare-reports', before, after, *flags) == code
        output = capsys.readouterr()
        assert output.err == ''
        assert output.out == """Report entries: 4 before, 4 after
Matched entries: 2 before, 2 after
Gained matches: 1
Lost matches: 1
Added entries: 1
Removed entries: 1

Address     Change         Before -> After
0x0000000a  lost           matched -> near; score 0 -> 1; first_difference null -> 4
0x00000010  changed        todo -> todo; score null -> 5; ours 0 -> 18; size 16 -> 20; first_difference 0 -> 2
0x00000020  removed        todo -> absent; score null; ours 0; size 12
0x00000100  added, gained  absent -> matched; score 0; ours 8; size 8
"""


@pytest.mark.parametrize('old', ['absent', 'matched', 'near', 'todo'])
@pytest.mark.parametrize('new', ['absent', 'matched', 'near', 'todo'])
def test_membership_and_status_transitions(tmp_path, monkeypatch, capsys, old, new):
    before = save(tmp_path / 'before', {} if old == 'absent' else {'A': row(old)})
    after = save(tmp_path / 'after', {} if new == 'absent' else {'0000000a': row(new)})
    lost = old == 'matched' and new != 'matched'
    assert run(monkeypatch, '--compare-reports', before, after, '--exit-on-loss') == int(lost)
    output = capsys.readouterr().out
    assert f'Lost matches: {int(lost)}\n' in output
    assert f'Gained matches: {int(new == "matched" and old != "matched")}\n' in output
    assert f'Added entries: {int(old == "absent" and old != new)}\n' in output
    assert f'Removed entries: {int(new == "absent" and old != new)}\n' in output
    if old == new:
        assert output.endswith('No changes.\n')
    else:
        assert output.count('0x0000000a') == 1
        assert f'{old} -> {new}' in output


def test_optional_fields_and_independent_size_changes(tmp_path, monkeypatch, capsys):
    unscored = row('todo', first_difference=0)
    del unscored['score']
    targets = {'verified': 1, 'differs': 0, 'unverified': 2}
    before = save(tmp_path / 'before', {'1': unscored, '2': row(score=None, targets=targets),
                                       '3': row(), '4': row()})
    after = save(tmp_path / 'after', {'1': row('todo', score=None, first_difference=0, targets=targets),
                                     '2': row(), '3': row(ours=9), '4': row(size=9)})
    assert run(monkeypatch, '--compare-reports', before, after, '--exit-on-loss') == 0
    out = capsys.readouterr().out
    assert 'score unrecorded -> null; targets unrecorded -> (verified=1, differs=0, unverified=2)' in out
    assert 'score null -> 0; targets (verified=1, differs=0, unverified=2) -> unrecorded' in out
    assert 'matched -> matched; ours 8 -> 9\n' in out
    assert 'matched -> matched; size 8 -> 9\n' in out


def test_saved_status_and_only_per_row_target_counts(tmp_path, monkeypatch, capsys):
    targets = dict(verified=2, differs=0, unverified=1)
    differing = dict(targets, differs=1)
    before = save(tmp_path / 'before', {
        '1': row(targets=targets), '2': row('near', targets=differing), '3': row(targets=targets),
        '4': row(targets=dict(targets, categories={'call': 1})),
    })
    after = save(tmp_path / 'after', {
        '1': row('near', score=1, first_difference=4, targets=differing),
        '2': row('near', targets=dict(differing, differs=2)),
        '3': row(targets=dict(targets, verified=3, unverified=0)),
        '4': row(targets=dict(targets, categories={'global': 1})),
    })
    assert run(monkeypatch, '--exit-on-loss', '--compare-reports', before, after) == 1
    out = capsys.readouterr().out
    assert 'Lost matches: 1\n' in out
    assert 'targets.differs 0 -> 1' in out
    assert 'near -> near; targets.differs 1 -> 2' in out
    assert 'matched -> matched; targets.verified 2 -> 3; targets.unverified 1 -> 0' in out
    assert '0x00000004' not in out
    assert 'demoted' not in out and 'address targets in' not in out


def test_compare_checker_generated_rows(tmp_path, monkeypatch, capsys):
    marker = Marked('src/a.cpp', 0x1000, 'sample', 'void', [])
    # A one-byte ret in both images. The second map omits the symbol.
    image = SimpleNamespace(read=lambda va, size: b'\xc3', fixups=(), base=0x1000,
                            sections=[SimpleNamespace(va=0x1000, vsize=1)])
    linked = LinkMap(' 0001:00000000 00000001H .text CODE\n'
                     ' 0001:00000000 ?sample@@YAXXZ 00401000 f a.obj\n')
    before, after = tmp_path / 'before.json', tmp_path / 'after.json'
    for path, linkmap in [(before, linked), (after, LinkMap(''))]:
        ours = check.reduced.Image(linkmap, image)
        entry, _ = check.check_one(marker, {'size': '1'}, ours, image, None, None, None)
        report = {f'{marker.retail:08x}': entry}
        check.settle_statuses(report)
        check.write_report(path, report, merge=False)

    assert run(monkeypatch, '--compare-reports', str(before), str(after), '--exit-on-loss') == 1
    out = capsys.readouterr().out
    assert 'matched -> todo; score 0 -> null; ours 1 -> 0; first_difference null -> 0' in out
    assert 'targets (verified=0, differs=0, unverified=0) -> unrecorded' in out


@pytest.mark.parametrize('raw,message', [
    (b'', 'Expecting value'), (b'va,status\n10,todo', 'Expecting value'), (b'{"10":', 'Expecting value'),
    (b'\xff', 'utf-8'), (b'null', 'object keyed'), (b'[]', 'object keyed'),
    (b'{"A": {}, "A": {}}', 'duplicate JSON key'),
    (b'{"a": {"score": 0, "score": 1}}', 'duplicate JSON key'),
    (b'{"a": {"extra": NaN}}', 'invalid JSON constant'),
    (b'{"units": []}', 'objdiff'), (b'{"measures": {}}', 'objdiff'),
    (b'{"10": []}', 'report row'),
])
def test_invalid_input_has_no_partial_output(tmp_path, monkeypatch, capsys, raw, message):
    before = save(tmp_path / 'before', {'10': row()})
    after = tmp_path / 'after'
    after.write_bytes(raw)
    assert run(monkeypatch, '--compare-reports', before, str(after), '--exit-on-loss') == 2
    output = capsys.readouterr()
    assert output.out == ''
    assert str(after) in output.err and message in output.err


def test_invalid_before_with_valid_after(tmp_path, monkeypatch, capsys):
    before = tmp_path / 'before.json'
    before.write_text('{"10":', encoding='utf-8')
    after = save(tmp_path / 'after.json', {'10': row()})
    assert run(monkeypatch, '--compare-reports', str(before), after, '--exit-on-loss') == 2
    output = capsys.readouterr()
    assert output.out == ''
    assert str(before) in output.err and 'Expecting value' in output.err


@pytest.mark.parametrize('key', ['', '0x10', ' 10', '10 ', '+1', '-1', 'gg', '123456789'])
def test_invalid_address(tmp_path, monkeypatch, capsys, key):
    path = save(tmp_path / 'input', {key: row()})
    assert run(monkeypatch, '--compare-reports', path, path) == 2
    assert 'invalid retail address' in capsys.readouterr().err


def test_normalized_address_collision(tmp_path, monkeypatch, capsys):
    path = save(tmp_path / 'input', {'A': row(), '0000000a': row()})
    assert run(monkeypatch, '--compare-reports', path, path) == 2
    assert 'duplicate retail address 0x0000000a' in capsys.readouterr().err


@pytest.mark.parametrize('field', ['status', 'ours', 'size', 'first_difference'])
def test_missing_required_field(tmp_path, monkeypatch, capsys, field):
    entry = row()
    del entry[field]
    path = save(tmp_path / 'input', {'ab': entry})
    assert run(monkeypatch, '--compare-reports', path, path) == 2
    err = capsys.readouterr().err
    assert path in err and 'ab' in err and field in err


@pytest.mark.parametrize('field,value', [
    ('status', 'unknown'), ('status', None), ('status', {}),
    ('ours', None), ('ours', True), ('size', 8.5), ('size', -1),
    ('score', '0'), ('score', False), ('first_difference', -1),
    ('targets', None), ('targets', []), ('targets', {'verified': 1}),
    ('targets', {'verified': 1, 'differs': 0, 'unverified': False}),
])
def test_invalid_row_field(tmp_path, monkeypatch, capsys, field, value):
    path = save(tmp_path / 'input', {'ab': row(**{field: value})})
    assert run(monkeypatch, '--compare-reports', path, path) == 2
    err = capsys.readouterr().err
    assert path in err and 'ab' in err and field in err


def test_rejects_even_empty_caveats_on_a_later_row(tmp_path, monkeypatch, capsys):
    path = save(tmp_path / 'snapshot.json', {'10': row(), '20': row(caveats=[])})
    assert run(monkeypatch, '--compare-reports', path, path) == 2
    assert '20: expected a full-check report, found a reduced-image row' in capsys.readouterr().err


def test_filtered_reports_can_look_complete(tmp_path, monkeypatch, capsys):
    before = save(tmp_path / 'before', {'10': row(), '20': row()})
    after = str(tmp_path / 'after')
    # With no existing report, checking only 0x10 makes 0x20 look removed.
    check.write_report(after, {'10': row()}, merge=True)
    assert run(monkeypatch, '--compare-reports', before, after, '--exit-on-loss') == 1
    assert 'removed, lost' in capsys.readouterr().out
    # Checking only 0x20 keeps the old row for 0x10. The report cannot show that the rows come from different runs.
    check.write_report(after, {'20': row()}, merge=True)
    assert run(monkeypatch, '--compare-reports', before, after, '--exit-on-loss') == 0
    assert capsys.readouterr().out.endswith('No changes.\n')


def test_relative_paths_same_file_and_no_project_io(tmp_path, monkeypatch, capsys):
    monkeypatch.chdir(tmp_path)
    save(tmp_path / 'saved report.json', {'ffffffff': row()})
    original = (tmp_path / 'saved report.json').read_bytes()

    def unexpected(*args, **kwargs):
        pytest.fail('offline comparison reached a build, retail, inventory or report operation')

    for module, name in [(check, 'retail_xbe_path'), (check, 'check_retail'), (check.build, 'build'),
                         (check, 'read_rows'), (check, 'write_rows'), (check, 'write_report')]:
        monkeypatch.setattr(module, name, unexpected)
    assert run(monkeypatch, '--compare-reports', 'saved report.json', 'saved report.json') == 0
    assert capsys.readouterr().out.endswith('No changes.\n')
    assert (tmp_path / 'saved report.json').read_bytes() == original
    assert list(tmp_path.iterdir()) == [tmp_path / 'saved report.json']
    assert run(monkeypatch, '--compare-reports', 'saved report.json', 'missing.json') == 2
    output = capsys.readouterr()
    assert output.out == '' and 'missing.json' in output.err


@pytest.mark.parametrize('args', [
    ['--exit-on-loss'], ['--exit-on-loss', '--scores'], ['--compare-reports'], ['--compare-reports', 'a'],
    *[['--compare-reports', 'a', 'b', *extra] for extra in
      (['100'], ['--scores'], ['--fast'], ['--no-build'], ['--jobs', '0'])],
])
def test_invalid_arguments(monkeypatch, capsys, args):
    assert run(monkeypatch, *args) == 2
    output = capsys.readouterr()
    assert output.out == '' and '--compare-reports' in output.err


def test_legacy_scores_dispatch_and_fast_abbreviation(tmp_path, monkeypatch, capsys):
    # --scores exits before --fast checks for addresses. The abbreviation --fa alone reaches that check.
    monkeypatch.setattr(check, 'ROOT', str(tmp_path))
    (tmp_path / 'build').mkdir()
    save(tmp_path / 'build/report.json', {'10': row('todo', score=None, source='src/a.cpp')})
    assert run(monkeypatch, '--scores', '--fast') == 0
    assert capsys.readouterr().out == 'va,score,size,ours,status,source\n10,,8,8,todo,src/a.cpp\n'
    assert run(monkeypatch, '--fa') == 2
    assert '--fast checks the functions it is given' in capsys.readouterr().err
