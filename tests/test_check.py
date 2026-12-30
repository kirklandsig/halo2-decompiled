"""Test tools/check.py with synthetic machine code, linker maps and builds.

Start with run for byte, address field and jump table comparisons.
The command-line tests at run_main cover jobs, --no-build and offline
--scores output. Start at fake_tree for reduced builds and at caveat_images
for warnings about differences from a full build.

Run pytest tests/test_check.py from the repository root. Tests that check
address targets also read config/globals.csv.
"""
import json
import os

import pytest

import check
import reduced
from check import (check_function, check_unique_markers, compare, difference_score, parse_addresses,
                   relative_ok, write_report)
from check_targets import masked_offsets
from image_samples import HI, LO, JUMP_TABLE_FIELDS, jump_table_function, image, call
from standins import Marked, standin_names
from xbe import Section


def test_compare_masks_only_listed_fields():
    # Both functions start at 0x401000 for this comparison. The four-byte
    # address between the mov opcode and the ret starts at 0x401001.
    ours = bytes.fromhex('a1' '00204000' 'c3')
    theirs = bytes.fromhex('a1' '88e75500' 'c3')
    assert compare(ours, theirs, masked_offsets(0x401000, 6, {0x401001})) is None
    assert compare(ours, theirs, set()) == 1


def test_compare_unequal_lengths():
    assert compare(bytes.fromhex('33c0c3'), bytes.fromhex('33c0'), set()) == 2


def test_relative_fields_must_leave_in_retail():
    call_out = bytes.fromhex('e8' '10000000' 'c3')     # call va+0x15, outside a 6-byte function
    jump_self = bytes.fromhex('e9' 'fbffffff' 'c3')    # jmp va, inside
    assert relative_ok(call_out, 0x401000, call_out, 0x1000, 1)
    assert not relative_ok(call_out, 0x401000, jump_self, 0x1000, 1)


def run(full, start, theirs, theirs_va=0x1000, absolute=(), relative=()):
    """Compare our bytes at start with retail's bytes at theirs_va.

    absolute and relative list field addresses in our image. LO and HI
    bound the retail address range. Return the status, first differing
    byte offset or None, listing lines and length of our code.
    """
    return check_function(full, start, theirs, theirs_va, set(absolute), set(relative), LO, HI)


def test_absolute_field_must_be_an_address_in_retail():
    ours = bytes.fromhex('b8' '00204000' 'c3')
    status, first, _, _ = run(ours, 0x401000, bytes.fromhex('b8' '2a000000' 'c3'), absolute={0x401001})
    assert first == 1 and status == 'near'
    assert run(ours, 0x401000, bytes.fromhex('b8' '00204000' 'c3'), absolute={0x401001})[:2] == ('matched', None)


@pytest.mark.parametrize('kind', ['relative', 'absolute'])
def test_internal_target_must_fit_both_functions(kind):
    # Both fields point to offset 5, the last byte in our function and just past retail's end.
    def code(base):
        if kind == 'relative':
            return bytes.fromhex('e900000000')
        return b'\xb8' + (base + 5).to_bytes(4, 'little')

    ours, theirs = code(0x401000) + b'\xc3', code(0x1000)
    fields = {kind: {0x401001}}
    assert run(ours, 0x401000, theirs, **fields)[:2] == ('todo', 1)
    assert run(ours, 0x401000, theirs + b'\xc3', **fields)[:2] == ('matched', None)
    if kind == 'absolute':
        assert run(ours[:5], 0x401000, theirs + b'\xc3', **fields)[:2] == ('todo', 1)


def test_field_straddling_the_start_is_not_masked():
    status, first, _, _ = run(bytes.fromhex('c3'), 0x401000, bytes.fromhex('90'), relative={0x400ffd})
    assert first == 0 and status == 'near'


def test_disjoint_field_is_ignored():
    assert run(bytes.fromhex('c3'), 0x401000, bytes.fromhex('c3'), relative={0x400ff0})[1] is None


def test_failed_relative_field_is_not_masked():
    # The opcodes match. Our jump leaves the function and retail's jumps back to its start.
    jump_self = bytes.fromhex('e9' 'fbffffff' 'c3')
    jump_out = bytes.fromhex('e9' '10000000' 'c3')
    status, first, _, _ = run(jump_out, 0x401000, jump_self, 0x1000, relative={0x401001})
    assert first == 1 and status == 'near'


def test_difference_score_is_zero_when_matched():
    status, _, lines, length = run(bytes.fromhex('b8' '01000000' 'c3'), 0x401000, bytes.fromhex('b8' '01000000' 'c3'))
    assert status == 'matched' and difference_score(status, lines, length, 6) == 0


def test_difference_score_counts_differing_instructions_and_length():
    ours = bytes.fromhex('b8' '01000000' '90' 'c3')    # mov eax, 1; nop; ret
    theirs = bytes.fromhex('b8' '02000000' 'c3')       # mov eax, 2; ret
    status, _, lines, length = run(ours, 0x401000, theirs)
    differing = sum(1 for line in lines if line.startswith('  !!'))
    assert status == 'todo' and differing >= 1
    assert difference_score(status, lines, length, len(theirs)) == differing + 1
    # Match retail's mov but keep the extra nop so the one-byte length penalty stays the same.
    matching_mov = bytes.fromhex('b8' '02000000' '90' 'c3')
    status2, _, lines2, length2 = run(matching_mov, 0x401000, theirs)
    assert difference_score(status2, lines2, length2, len(theirs)) < difference_score(status, lines, length, len(theirs))


def test_failed_field_counts_as_differing_instruction():
    # The two nops already differ from retail, the limit for 'near'.
    # A difference in the five-byte jmp puts the count over that limit.
    ours = bytes.fromhex('e9' '10000000' '90' '90' 'c3')
    theirs = bytes.fromhex('e9' 'fbffffff' '91' '91' 'c3')
    assert run(ours, 0x401000, theirs, relative={0x401001})[0] == 'todo'
    same_jmp = theirs[:5] + ours[5:]
    assert run(same_jmp, 0x401000, theirs)[0] == 'near'


def test_incomplete_disassembly_is_todo():
    # 0f is not decodable on its own
    assert run(bytes.fromhex('0f'), 0x401000, bytes.fromhex('c3'))[0] == 'todo'


def test_ours_longer_with_fill_compares_retail_length():
    # The first cc is the jump displacement. Only the two bytes beyond retail's length are fill.
    assert run(bytes.fromhex('ebcc' 'cccc'), 0x401000, bytes.fromhex('ebcc'))[:2] == ('matched', None)


@pytest.mark.parametrize('opcode, fixups', [('b8', 'absolute'), ('e8', 'relative')])
def test_field_beyond_retail_length_is_not_masked(opcode, fixups):
    ours = bytes.fromhex(opcode + '00204000' + 'c3')
    status, first, _, _ = run(ours, 0x401000, bytes.fromhex(opcode + '90' + 'c3'), **{fixups: {0x401001}})
    assert first == 1 and status == 'todo'


def test_jump_table_entries_must_map_to_the_same_offsets():
    ours = jump_table_function(0x401000, (7, 8, 9))
    same = jump_table_function(0x1000, (7, 8, 9))
    assert run(ours, 0x401000, same, absolute=JUMP_TABLE_FIELDS)[:2] == ('matched', None)
    swapped = jump_table_function(0x1000, (7, 9, 8))
    assert run(ours, 0x401000, swapped, absolute=JUMP_TABLE_FIELDS)[1] == 16


def _differing_lines(lines):
    """Return (ours, retail) text pairs after the listing's five-character '  !! ' prefix."""
    return [tuple(side.strip() for side in line[5:].split('|'))
            for line in lines if line.startswith('  !!')]


def test_jump_table_entries_that_differ_only_by_layout_do_not_count():
    # the entries hold different addresses (the functions sit at different places) but the same offsets; only
    # the changed case body differs, and the table is compared as dwords, not decoded as instructions
    ours = jump_table_function(0x401000, (7, 8, 9))
    theirs = jump_table_function(0x1000, (7, 8, 9), case=b'\x91')
    status, first, lines, _ = run(ours, 0x401000, theirs, absolute=JUMP_TABLE_FIELDS)
    assert first == 7 and status == 'near'
    assert _differing_lines(lines) == [('nop', 'xchg ecx, eax')]
    assert sum(line[5:].startswith('dd ') for line in lines) == 3


def test_jump_table_entries_that_differ_count_once_each():
    ours = jump_table_function(0x401000, (7, 8, 9))
    theirs = jump_table_function(0x1000, (7, 9, 8), case=b'\x91')
    status, first, lines, _ = run(ours, 0x401000, theirs, absolute=JUMP_TABLE_FIELDS)
    assert first == 7 and status == 'todo'
    assert _differing_lines(lines) == [('nop', 'xchg ecx, eax'), ('dd 0x401008', 'dd 0x1009'),
                                       ('dd 0x401009', 'dd 0x1008')]


def _shifted_jump_table_function(base):
    """Add two fill bytes to jump_table_function so the tables at offsets 14 and 12 do not line up."""
    body = bytes.fromhex('ff2485') + (base + 14).to_bytes(4, 'little') + bytes.fromhex('90' '90' 'c3' '90909090')
    return body + b''.join((base + o).to_bytes(4, 'little') for o in (7, 8, 9))


def test_a_jump_table_that_does_not_line_up_scores_the_same_wherever_the_function_sits():
    # retail's table sits elsewhere, so ours is decoded as instructions; its entries are rebased to retail's
    # address first, so the count does not depend on where the link placed our function
    theirs = jump_table_function(0x1000, (7, 8, 9))
    counts = set()
    for base in (0x401000, 0x40a7c3):
        status, first, lines, _ = run(_shifted_jump_table_function(base), base, theirs,
                                      absolute={base + 3, base + 14, base + 18, base + 22})
        assert status == 'todo' and first == 3
        counts.add(sum(line.startswith('  !!') for line in lines))
    assert len(counts) == 1


def test_self_recursive_call_matches_when_retail_calls_itself():
    ours = bytes.fromhex('e8' 'fbffffff' 'c3')      # call own start
    assert run(ours, 0x401000, ours, relative={0x401001})[:2] == ('matched', None)


def test_call_elsewhere_inside_retail_is_a_difference():
    ours = bytes.fromhex('e8' 'fbffffff' 'c3')
    theirs = bytes.fromhex('e8' '00000000' 'c3')    # calls its own ret
    assert run(ours, 0x401000, theirs, relative={0x401001})[1] == 1


def test_loop_call_to_a_forwarder_is_a_difference_even_with_identical_displacement():
    """Check that calling a forwarder fails the target check even when the call bytes match.

    Retail's lookup and our forwarder both lie 0x1000 bytes past the start of walk.
    """
    linkmap = """ Preferred load address is 00400000
 0001:00000000 00001100H .text                   CODE
 0002:00000000 00000004H .data                   DATA
 0001:00000000       _walk                      00401000 f   a.obj
 0001:00000040       _advance                   00401040 f   a.obj
 0001:00000060       _lookup                    00401060 f   a.obj
 0001:00000080       _select                    00401080 f   a.obj
 0001:00001000       _forward                   00402000 f   b.obj
 0002:00000000       _g_4e0300                  00403000     a.obj
FIXUPS: 100a 9 9 fe5
"""

    def loop(base, field, advance, lookup, select):
        """Encode walk at base with one global address and three call targets.

        The calls start at offsets 9, 18 and 27. Each displacement starts
        one byte later, so a wrong lookup first differs at offset 19.
        """
        return (b'\xa1' + field.to_bytes(4, 'little') + bytes.fromhex('85 c0 74 17')  # guard / done
                + call(base + 9, advance) + bytes.fromhex('85 c0 74 0e')             # exhausted / done
                + call(base + 18, lookup) + bytes.fromhex('85 c0 74 ee')            # miss / advance
                + call(base + 27, select) + b'\xc3')

    retail_code = loop(0x1000, 0x4e0300, 0x1800, 0x2000, 0x2800)

    class LoopRetail(FieldRetail):
        base = 0x1000

        def read(self, va, size):
            assert (va, size) == (0x1000, len(retail_code))
            return retail_code

    retail = LoopRetail()
    markers = [Marked('src/a.cpp', va, name, 'void', []) for va, name in
               [(0x1000, 'walk'), (0x1800, 'advance'), (0x2000, 'lookup'), (0x2800, 'select')]]
    for lookup, status, first, score in [(0x401060, 'matched', None, 0), (0x402000, 'near', 19, 1)]:
        code = loop(0x401000, 0x403000, 0x401040, lookup, 0x401080)
        if lookup == 0x402000:
            assert code[18:23] == retail_code[18:23]
        ours = image(linkmap, {0x401000: code, 0x402000: call(0x402000, 0x401060) + b'\xc3'}, {0x401001})
        identity = check.Identity(ours.linkmap, {}, markers)
        targets = check.Targets(identity, ours.image, retail)
        entry, _ = check.check_one(markers[0], {'size': len(code)}, ours, retail, identity, None, targets)
        check.settle_statuses({'00001000': entry})
        assert (entry['status'], entry['first_difference'], entry['score']) == (status, first, score)
        assert entry['targets']['verified'] == 4 - score and entry['targets']['differs'] == score


def test_parse_addresses_rejects_non_hex():
    assert parse_addresses(['163ba0', '0x259d0']) == {0x163ba0, 0x259d0}
    with pytest.raises(SystemExit) as e:
        parse_addresses(['crc32_add_bytes'])
    assert 'not a hexadecimal' in str(e.value)


def test_duplicate_retail_markers_are_rejected():
    a, b = Marked('src/a.cpp', 0x1000, 'f', 'void', []), Marked('src/b.cpp', 0x1000, 'g', 'void', [])
    check_unique_markers([a, Marked('src/a.cpp', 0x2000, 'h', 'void', [])])
    with pytest.raises(SystemExit) as e:
        check_unique_markers([a, b])
    assert 'duplicate @retail 0x1000' in str(e.value)


def test_check_reads_standard_markers_like_any_other(tmp_path):
    """check.py takes its markers from build.marked_sources, so a "standard"
    marker is checked, and counts toward duplicates, like a plain one."""
    import build
    (tmp_path / 'src').mkdir()
    (tmp_path / 'src' / 'a.cpp').write_text('// @retail 0x1000 standard\nlong __stdcall f(long a)\n{\n}\n')
    (tmp_path / 'src' / 'b.cpp').write_text('// @retail 0x1000\nlong g(long a)\n{\n}\n')
    found = build.marked_sources(str(tmp_path))
    assert [(m.path, m.retail, m.name, m.standard) for m in found] == [
        ('src/a.cpp', 0x1000, 'f', True), ('src/b.cpp', 0x1000, 'g', False)]
    assert standin_names(found[:1]) == {('src/a.cpp', 0x1000): 'standin_a_0'}
    with pytest.raises(SystemExit, match='duplicate @retail 0x1000'):
        check_unique_markers(found)


def test_filtered_run_merges_into_the_report(tmp_path):
    path = str(tmp_path / 'report.json')
    write_report(path, {'a': 1, 'b': 1}, merge=False)
    write_report(path, {'b': 2}, merge=True)
    assert json.load(open(path)) == {'a': 1, 'b': 2}
    write_report(path, {'c': 3}, merge=False)
    assert json.load(open(path)) == {'c': 3}


def run_main(monkeypatch, *argv):
    """Run check.py in this process with the given arguments. Let the test catch SystemExit."""
    monkeypatch.setattr(check.sys, 'argv', ['check.py', *argv])
    check.main()


@pytest.mark.parametrize('argv, message', [
    (['--fast'], 'list their retail addresses'),
    (['--fast', '--no-build', '0x1000'], '--no-build is for the full check'),
    (['--fast', '--jobs', '0', '0x1000'], '--jobs takes a positive count'),
    (['--jobs', '0'], '--jobs takes a positive count'),
    (['--jobs', '-3', '0x1000'], '--jobs takes a positive count'),
    (['--jobs', 'four'], "invalid int value: 'four'"),
    (['--jobs', '2', '--no-build'], '--no-build does not build'),
])
def test_fast_arguments_are_checked(monkeypatch, capsys, argv, message):
    monkeypatch.setattr(check.build, 'build', lambda *a, **k: pytest.fail('a refused command ran the build'))
    with pytest.raises(SystemExit) as e:
        run_main(monkeypatch, *argv)
    assert e.value.code == 2
    assert message in capsys.readouterr().err


class Built(Exception):
    pass


@pytest.mark.parametrize('argv, jobs', [([], 1), (['--jobs', '1'], 1), (['--jobs', '6'], 6), (['0x1000', '--jobs', '3'], 3)])
def test_the_full_check_compiles_as_many_sources_at_once_as_jobs_says(monkeypatch, argv, jobs):
    """The full check defaults to one compiler job. The fast check defaults to two."""
    seen = []

    def fake_build(*args, **kwargs):
        seen.append((args, kwargs))
        raise Built

    monkeypatch.setattr(check, 'retail_xbe_path', lambda: __file__)
    monkeypatch.setattr(check, 'check_retail', lambda path: None)
    monkeypatch.setattr(check.build, 'build', fake_build)
    with pytest.raises(Built):
        run_main(monkeypatch, *argv)
    assert seen == [((), dict(jobs=jobs))]


@pytest.mark.parametrize('extra, expected_jobs', [('', 2), ('--jobs\n3\n', 3)])
def test_fast_reads_addresses_from_a_file_and_skips_the_full_build(monkeypatch, tmp_path, extra, expected_jobs):
    """@file lists work as for the full check, and --fast never starts a full build."""
    (tmp_path / 'list.txt').write_text(extra + '0x1000\n0x2000\n')
    seen = {}
    monkeypatch.setattr(check, 'retail_xbe_path', lambda: __file__)
    monkeypatch.setattr(check, 'check_retail', lambda path: None)
    monkeypatch.setattr(check, 'Xbe', lambda path: 'retail')
    monkeypatch.setattr(check, 'fast_check', lambda wanted, retail, jobs, started=None: seen.update(
        wanted=wanted, retail=retail, jobs=jobs) or 0)
    monkeypatch.setattr(check.build, 'build', lambda *a, **k: pytest.fail('--fast ran the full build'))
    with pytest.raises(SystemExit) as e:
        run_main(monkeypatch, '--fast', f'@{tmp_path / "list.txt"}')
    assert e.value.code == 0
    assert seen == dict(wanted={0x1000, 0x2000}, retail='retail', jobs=expected_jobs)


def test_an_interrupted_full_link_cannot_supply_either_checker(tmp_path, monkeypatch):
    folder = tmp_path / 'build'
    folder.mkdir()
    for name in ('halo2.map', 'halo2.exe', 'halo2.exe.building'):
        (folder / name).touch()
    monkeypatch.setattr(check, 'ROOT', str(tmp_path))
    monkeypatch.setattr(check, 'retail_xbe_path', lambda: __file__)
    monkeypatch.setattr(check, 'check_retail', lambda path: None)
    with pytest.raises(SystemExit, match='full link incomplete'):
        run_main(monkeypatch, '--no-build')
    assert check.reduced.FullBuild.load(str(tmp_path)) is None


def test_scores_still_reads_the_report_without_building(monkeypatch):
    paths = []
    monkeypatch.setattr(check, 'print_scores', lambda path: paths.append(path) or 0)
    monkeypatch.setattr(check, 'retail_xbe_path', lambda: pytest.fail('scores requested the retail image'))
    with pytest.raises(SystemExit) as exit_status:
        run_main(monkeypatch, '--scores', '--no-build', '--jobs', '4')
    assert exit_status.value.code == 0
    assert paths == [os.path.join(check.ROOT, 'build', 'report.json')]


def test_scores_dispatch_and_fast_abbreviation(tmp_path, monkeypatch, capsys):
    # --scores exits before --fast checks for addresses. The abbreviation --fa alone reaches that check.
    monkeypatch.setattr(check, 'ROOT', str(tmp_path))
    (tmp_path / 'build').mkdir()
    row = dict(status='todo', ours=8, size=8, first_difference=None, score=None, source='src/a.cpp')
    (tmp_path / 'build/report.json').write_text(json.dumps({'10': row}), encoding='utf-8')
    with pytest.raises(SystemExit) as scores:
        run_main(monkeypatch, '--scores', '--fast')
    assert scores.value.code == 0
    assert capsys.readouterr().out == 'va,score,size,ours,status,source\n10,,8,8,todo,src/a.cpp\n'
    with pytest.raises(SystemExit) as abbreviated:
        run_main(monkeypatch, '--fa')
    assert abbreviated.value.code == 2
    assert '--fast checks the functions it is given' in capsys.readouterr().err


# ------------------------------------------------------------ a fake tree

# 0x1000 (src/a.cpp) calls 0x2000 (src/b.cpp), which calls 0x3000 (src/c.cpp);
# 0x4000 (src/d.cpp) calls 0x5000 (src/stubs/s.cpp); src/e.cpp calls 0x1000
CALLS = {0x1000: '00002000', 0x2000: '00003000', 0x3000: '', 0x4000: '00005000', 0x5000: '', 0x6000: '00001000'}
ROWS = {va: {'va': f'{va:08x}', 'size': '1', 'calls': calls, 'status': 'todo', 'source': ''}
        for va, calls in CALLS.items()}
MARKED = [Marked('src/a.cpp', 0x1000, 'f1000', 'void', []), Marked('src/b.cpp', 0x2000, 'f2000', 'void', []),
          Marked('src/c.cpp', 0x3000, 'f3000', 'void', []), Marked('src/d.cpp', 0x4000, 'f4000', 'void', []),
          Marked('src/e.cpp', 0x6000, 'f6000', 'void', [])]
STUBS = [Marked('src/stubs/s.cpp', 0x5000, 's5000', 'void', [], stub=True)]

REDUCED_MAP = '''  Preferred load address is 00400000

 0001:00000000 00000100H .text                   CODE

  Address         Publics by Value              Rva+Base     Lib:Object

 0001:00000000       ?f1000@@YIXXZ              00401000 f   a.obj
 0001:00000010       ?f4000@@YIXXZ              00401010 f   d.obj
 0001:00000020       ?f2000@@YIXXZ              00401020 f   b.obj
'''


class Retail:
    base = 0x10000
    sections = [Section('.text', 0x1000, 0x10000, 0, 0x10000, 0)]

    def read(self, va, size):
        return b'\xc3'


@pytest.fixture
def fake_tree(monkeypatch, tmp_path):
    """Return the temporary tree root and a dict that records the arguments to build.build.

    There is no full build. Each function in the reduced image consists
    of a single ret, just like its counterpart in Retail.
    """
    (tmp_path / 'config').mkdir()
    (tmp_path / 'build').mkdir()
    for name in ('functions.csv', 'report.json'):
        (tmp_path / ('config' if name.endswith('.csv') else 'build') / name).write_text('untouched')
    asked = {}

    def fake_build(root, **kwargs):
        asked.update(kwargs, root=root)
        kwargs['timings'].update(compile=0.0, compiled=0, link=1.0)
        return 'reduced.map'

    monkeypatch.setattr(check, 'read_rows', lambda path: {va: dict(row) for va, row in ROWS.items()})
    monkeypatch.setattr(check.build, 'marked_sources', lambda root: MARKED)
    monkeypatch.setattr(check.build, 'stub_sources', lambda root: STUBS)
    monkeypatch.setattr(check.build, 'build', fake_build)
    monkeypatch.setattr(check.reduced.Image, 'read', staticmethod(lambda map_path, image_path: image(
        REDUCED_MAP, {0x401000: b'\xc3', 0x401010: b'\xc3', 0x401020: b'\xc3'})))
    monkeypatch.setattr(check, 'write_rows', lambda *a: pytest.fail('--fast wrote config/functions.csv'))
    return tmp_path, asked


def test_full_check_refuses_an_empty_marker_scan(tmp_path, monkeypatch, capsys):
    monkeypatch.setattr(check, 'ROOT', str(tmp_path))
    monkeypatch.setattr(check, 'full_image', lambda args: image(REDUCED_MAP, {}))
    monkeypatch.setattr(check, 'Xbe', lambda path: Retail())
    monkeypatch.setattr(check, 'read_rows', lambda path: {})
    monkeypatch.setattr(check.build, 'marked_sources', lambda: [])
    monkeypatch.setattr(check.build, 'stub_sources', lambda: STUBS)
    monkeypatch.setattr(check, 'write_rows', lambda *args: pytest.fail('empty scan rewrote the inventory'))
    assert check.full_check(None, set(), None) == 1
    assert 'no @retail' in capsys.readouterr().out
    assert not (tmp_path / 'build' / 'report.json').exists()


def test_fast_writes_only_its_own_report(fake_tree, capsys):
    root, asked = fake_tree
    assert check.fast_check({0x1000, 0x4000}, Retail(), 2, root=str(root)) == 0
    out = capsys.readouterr().out
    assert 'MATCH  00001000 f1000' in out and 'MATCH  00004000 f4000' in out
    assert 'fast check: 2 of 2 match on a reduced image of 5 sources' in out
    assert (root / 'config' / 'functions.csv').read_text() == 'untouched'
    assert (root / 'build' / 'report.json').read_text() == 'untouched'
    report = json.loads((root / 'build' / 'report-fast.json').read_text())
    assert report['00001000']['status'] == 'matched' and report['00004000']['first_difference'] is None


def test_fast_builds_one_image_of_the_union_of_reduced_units(fake_tree):
    """Both requested functions share one reduced.img. Follow calls from
    their sources down to the stubs. Exclude e.cpp, which only calls f1000.
    Ask the build to reuse the image if its inputs are unchanged.
    """
    root, asked = fake_tree
    check.fast_check({0x1000, 0x4000}, Retail(), jobs=3, root=str(root))
    assert asked['units'] == {'src/a.cpp', 'src/b.cpp', 'src/c.cpp', 'src/d.cpp', 'src/stubs/s.cpp'}
    assert asked['image'].endswith(os.path.join('build', 'fast', 'reduced.img'))
    assert asked['reuse'] is True and asked['jobs'] == 3 and asked['include'] == ()


def test_fast_without_a_full_build_says_so(fake_tree, capsys):
    root, _ = fake_tree
    check.fast_check({0x1000}, Retail(), 2, root=str(root))
    out = capsys.readouterr().out
    caveats = [l for l in out.splitlines() if l.startswith('CAVEAT')]
    assert caveats == [f'CAVEAT {check.NO_FULL_BUILD}']
    report = json.loads((root / 'build' / 'report-fast.json').read_text())
    assert report['00001000']['caveats'] == [check.NO_FULL_BUILD]


FIELD_MAP = REDUCED_MAP.replace('CODE\n', 'CODE\n 0002:00000000 00000100H .data                   DATA\n') + (
    ' 0002:00000000       ?g_4e0300@@3JA             00402000     a.obj\n')


class FieldRetail(Retail):
    """f1000 reads 4 bytes past retail's g_4e0300."""
    sections = [Section('.text', 0x1000, 0x500000, 0, 0x500000, 0)]

    def read(self, va, size):
        return bytes.fromhex('a1' '04034e00' 'c3') if va == 0x1000 else b'\xc3'


def test_fast_applies_the_address_field_rule(fake_tree, monkeypatch, capsys):
    """The bytes match after masking the address. Our mov reads g_4e0300
    and retail's reads g_4e0300 + 4, so the target check changes the
    status from matched to near.
    """
    root, _ = fake_tree
    monkeypatch.setattr(check, 'read_rows', lambda path: {va: dict(row, size='6' if va == 0x1000 else '1')
                                                          for va, row in ROWS.items()})
    monkeypatch.setattr(check.reduced.Image, 'read', staticmethod(lambda map_path, image_path: image(
        FIELD_MAP, {0x401000: bytes.fromhex('a1' '00204000' 'c3')}, fixups={0x401001})))
    assert check.fast_check({0x1000}, FieldRetail(), 2, root=str(root)) == 1
    out = capsys.readouterr().out
    assert 'MATCH' not in out and 'fast check: 0 of 1 match' in out
    assert ('DIFF   00001000 f1000 at +0x1 (6 bytes, retail 6), score 1\n'
            "  !! address field at +0x1: ours leads to g_4e0300 (0x4e0300 in retail), retail's to 0x4e0304\n") in out
    assert out.rstrip().splitlines()[-2].endswith('; 1 demoted from matched for a differing field')
    report = json.loads((root / 'build' / 'report-fast.json').read_text())
    assert report['00001000']['status'] == 'near' and report['00001000']['first_difference'] == 1


def test_fast_reports_an_unmarked_address(fake_tree, capsys):
    root, _ = fake_tree
    assert check.fast_check({0x1000, 0x9000}, Retail(), 2, root=str(root)) == 1
    assert 'no @retail marker in src/ for: 0x9000' in capsys.readouterr().out


# ------------------------------------------------------------ caveats

CAVEAT_MAP = '''  Preferred load address is 00400000

 0001:00000000 00000100H .text                   CODE

  Address         Publics by Value              Rva+Base     Lib:Object

 0001:00000000       ?target@@YIXXZ             00401000 f   a.obj
 0001:00000020       ?callee@@YIXXZ             00401020 f   b.obj

FIXUPS: 1001 5
'''


def caveat_images(callee_in_full=b'\x33\xc0\xc3'):
    """Return the reduced and full images. Both contain a call from target
    to callee. In the reduced image an extra call and a global reference
    point to the image base (0x400000), marking them as unresolved.
    callee_in_full supplies the callee's bytes in the full image.
    """
    ours = image(CAVEAT_MAP, {0x401000: call(0x401000, 0x401020) + call(0x401005, 0x400000)
                              + bytes.fromhex('a1') + (0x400000).to_bytes(4, 'little') + b'\xc3',
                              0x401020: b'\x31\xc0\xc3'}, fixups={0x40100b})
    full = image(CAVEAT_MAP.replace('FIXUPS: 1001 5', 'FIXUPS: 1001'),
                 {0x401000: call(0x401000, 0x401020) + b'\xc3', 0x401020: callee_in_full})
    return ours, full


class FakeIdentity:
    address_of = {'?callee@@YIXXZ': 0x2000}


def full_build(full, built, obj_dir):
    """Wrap the full image with its link time and object directory for timestamp comparisons."""
    return reduced.FullBuild(full.linkmap, full.image, built, str(obj_dir))


def test_caveats_name_what_the_reduced_image_leaves_out():
    ours, _ = caveat_images()
    target = ours.linkmap.find('target')[0]
    assert check.fast_caveats(ours, target, None, FakeIdentity()) == [
        '1 call and 1 global reference reach what the reduced image leaves out (unresolved); the full build may '
        'inline such a function, or build differently around such a global']


def test_caveats_compare_unchanged_code_with_the_last_full_build(tmp_path):
    """Both objects have modification time 1000, before the full link at 2000.
    The target differs in length. The callee encodes xor eax, eax as 31 c0
    in the reduced image and 33 c0 in the full image.
    """
    for name in ('a.obj', 'b.obj'):
        (tmp_path / name).write_bytes(b'')
        os.utime(tmp_path / name, (1000, 1000))
    ours, full = caveat_images()
    target = ours.linkmap.find('target')[0]
    notes = check.fast_caveats(ours, target, full_build(full, 2000, tmp_path), FakeIdentity())
    assert notes[1:] == [
        'it builds differently here than in the last full build of the same source; trust the full check for it',
        'its callee 0x2000 builds differently here than in the last full build (link-time code generation '
        'outside the reduced image); trust the full check for it']
    # A link at 500 predates both objects, so only the unresolved references produce a caveat.
    assert check.fast_caveats(ours, target, full_build(full, 500, tmp_path), FakeIdentity()) == notes[:1]
    # Give the callee identical bytes in both images. Only its caveat disappears.
    ours, full = caveat_images(callee_in_full=b'\x31\xc0\xc3')
    assert len(check.fast_caveats(ours, target, full_build(full, 2000, tmp_path), FakeIdentity())) == 2
