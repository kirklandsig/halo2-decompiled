"""Test how tools/matching/steer_lint.py classifies edits to marked C++ functions.

Start at test_each_class for individual edits, test_verdicts for verdict
ranking and test_report_and_exit_status for command-line output.

Run pytest tests/test_steer_lint.py. Most tests compare source strings.
The --base and moved-source tests each create a temporary Git repository.
"""
from collections import Counter

import pytest

from matching import steer_lint
from source_samples import git, init_source_repo

BEFORE = '''#include "a.h"

// @retail 0x1000
long f(s_thing *thing, long count)
{
	s_tag *tags = g_tags;
	long total = 0;
	long i;
	for (i = 0; i < count; i++)
		total += tags[i].size;
	if (!thing->flags || thing->size < 4)
		return 0;
	thing->size = thing->size + 1;
	return total + thing->size;
}

// @retail 0x2000
long g(void)
{
	return 0;
}
'''


def classes(before, after):
    """Return each changed hunk's class and reason for the sample function f."""
    address = 0x1000
    return [(c, why) for c, why, *_ in steer_lint.lint_text(before, after, addresses={address})[address]]


def edit(old, new, text=BEFORE):
    """Replace every occurrence of old in the sample and fail if none occurs."""
    assert old in text
    return text.replace(old, new)


@pytest.mark.parametrize('old, new, expected', [
    ('total + thing->size', 'thing->size + total', 'order'),
    ('\tlong total = 0;\n\tlong i;\n', '\tlong i;\n\tlong total = 0;\n', 'moved'),
    ('long i;\n', '', 'declaration'),
    ('thing->size = thing->size + 1;', 'thing->size++;', 'spelling'),
    ('!thing->flags', 'thing->flags == 0', 'spelling'),
    ('\tif (!thing->flags || thing->size < 4)\n',
     '\tbool empty = !thing->flags || thing->size < 4;\n\tif (empty)\n', 'flag local'),
    ('\treturn total + thing->size;\n', '\tlong size = thing->size;\n\treturn total + size;\n', 'one-use local'),
    ('\treturn total + thing->size;\n', '\tlong &size = thing->size;\n\treturn total + size;\n', 'reference local'),
    ('long i;', 'volatile long i;', 'volatile'),
    ('long i;', 'short i;', 'type'),
    ('total += tags[i].size;', 'total += (long)tags[i].size;', 'cast'),
    ('thing->size = thing->size + 1;', 'thing_grow(thing);', 'helper'),
    ('thing->size = thing->size + 1;', 'invented_call(thing);', 'other'),
])
def test_each_class(old, new, expected):
    text = edit(old, new)
    # Declare thing_grow in both versions so the linter recognizes an
    # existing helper. invented_call has no declaration.
    found = classes(BEFORE.replace('#include "a.h"', '#include "a.h"\nvoid thing_grow(s_thing *thing);'),
                    text.replace('#include "a.h"', '#include "a.h"\nvoid thing_grow(s_thing *thing);'))
    assert found and found[0][0] == expected, found


def test_address_filter_reviews_an_abstract_constructor(tmp_path):
    before = '''// @retail 0x1000 deleting c_base
// @retail 0x2000 abstract
c_base::c_base()
{
    ready = false;
}
'''
    after = before.replace('ready = false;', '__assume(0);')
    found = steer_lint.lint_text(before, after, root=tmp_path, addresses={0x1000, 0x2000})
    assert list(found) == [0x2000]
    assert steer_lint.verdict(found[0x2000]) == 'banned'


def test_a_prototype_can_come_between_the_marker_and_the_definition():
    text = '// @retail 0x1000 standard\nvoid f();\nvoid f() { use("}"); }'
    assert steer_lint.functions(text) == {0x1000: (0, len(text))}


def test_a_removed_alias_is_an_inlined_local():
    after = edit('\ts_tag *tags = g_tags;\n', '').replace('tags[i]', 'g_tags[i]')
    assert {c for c, _ in classes(BEFORE, after)} == {'inlined local'}


def test_a_control_restructure_spread_over_hunks_counts_as_content():
    after = edit('\tif (!thing->flags || thing->size < 4)\n\t\treturn 0;\n\tthing->size = thing->size + 1;\n'
                 '\treturn total + thing->size;\n',
                 '\tif (thing->flags && thing->size >= 4)\n\t{\n\t\tthing->size = thing->size + 1;\n'
                 '\t\treturn total + thing->size;\n\t}\n\treturn 0;\n')
    found = classes(BEFORE, after)
    assert found and all(c in steer_lint.CONTENT for c, _ in found)


def test_unchanged_functions_and_comments_are_left_out():
    after = edit('long i;', 'long i; // the index (called once)')
    assert steer_lint.lint_text(BEFORE, after) == {}


def test_an_added_include_is_content_and_other_outside_changes_are_read():
    found = steer_lint.lint_text(BEFORE, edit('#include "a.h"\n', '#include "a.h"\n#include "b.h"\n'))
    assert [c for c, *_ in found[None]] == ['include']
    found = steer_lint.lint_text(BEFORE, edit('#include "a.h"\n', '#include "a.h"\nlong g_extra;\n'))
    assert [c for c, *_ in found[None]] == ['other']


def test_summary_counts_outside_changes_once_per_file():
    counts = Counter()
    found = steer_lint.lint_text(BEFORE, 'long x;\n' + BEFORE + 'long y;\n')
    assert len(found[None]) == 2
    for path in ('a.cpp', 'b.cpp'):
        steer_lint.report(path, found, counts=counts)
    assert counts == {'match only': 2}
    assert 'one per file for changes outside marked functions' in steer_lint.summary(counts)


def test_verdicts():
    """The worst hunk determines the verdict for the whole function."""
    assert steer_lint.verdict([('helper', '', [], []), ('type', '', [], [])]) == 'content'
    assert steer_lint.verdict([('helper', '', [], []), ('one-use local', '', [], [])]) == 'match only'
    assert steer_lint.verdict([('helper', '', [], []), ('order', '', [], [])]) == 'match only'
    assert steer_lint.verdict([('order', '', [], []), ('banned', '', [], []), ('type', '', [], [])]) == 'banned'


@pytest.mark.parametrize('old, new, why', [
    ('long i;', 'long i;\n\tlong spare = 0;', 'unused local spare'),
    ('\tlong total = 0;\n', '\tlong total = 0;\n\ttotal = 1;\n\ttotal = 0;\n', 'dead store to total'),
    ('\t\treturn 0;\n', '\t\treturn thing ? 0 : 0;\n', 'identical arms of ?:'),
    ('\tthing->size = thing->size + 1;\n',
     '\tif (count)\n\t{\n\t\tthing->size = thing->size + 1;\n\t}\n\telse\n\t{\n\t\tthing->size = thing->size + 1;\n'
     '\t}\n', 'identical if and else arms'),
])
def test_banned_forms(old, new, why):
    found = steer_lint.lint_text(BEFORE, edit(old, new), addresses={0x1000})[0x1000]
    assert ('banned', why) in [(c, w) for c, w, *_ in found]
    assert steer_lint.verdict(found) == 'banned'


def test_report_and_exit_status(lint_edit):
    after = edit('total + thing->size', 'thing->size + total')
    status, out = lint_edit(BEFORE, after)
    assert status == 1
    assert '0x1000: match only (1 hunk)' in out and 'match only: order' in out and '+ return thing->size + total;' in out


@pytest.mark.parametrize('old, new, expected', [
    ('long i;', 'volatile long i;', ('volatile', 'volatile on i: needs a comment saying why')),
    ('thing->size = thing->size + 1;', '*(long volatile *)&thing->size = thing->size + 1;',
     ('volatile', 'volatile on data reached through thing: needs a comment saying why')),
    ('return total + thing->size;', 'return total + *(long const volatile *)&count;',
     ('volatile', 'volatile on count: needs a comment saying why')),
    ('s_tag *tags = g_tags;', 's_tag *tags = *(s_tag *volatile *)&g_tags;',
     ('banned', 'volatile on g_tags, not a parameter, a local or data reached through a pointer')),
    ('long i;', 'static volatile long i;',
     ('banned', 'volatile on i, not a parameter, a local or data reached through a pointer')),
])
def test_volatile_is_banned_only_on_a_global(old, new, expected):
    found = classes(BEFORE, edit(old, new))
    assert found == [expected]
    assert steer_lint.verdict([(found[0][0], '', [], [])]) == (
        'banned' if expected[0] == 'banned' else 'match only')


def test_a_volatile_parameter_is_match_only_and_a_volatile_global_banned():
    found = classes(BEFORE, edit('long f(s_thing *thing, long count)', 'long f(s_thing *thing, long volatile count)'))
    assert [c for c, _ in found] == ['volatile']
    found = steer_lint.lint_text(BEFORE, edit('#include "a.h"\n', '#include "a.h"\nlong volatile g_extra;\n'))
    assert [c for c, *_ in found[None]] == ['banned']


@pytest.mark.parametrize('old, new, what', [
    ('\tfor (i = 0;', '\tif (count == 0)\n\t\treturn 0;\n\tfor (i = 0;', 'an early return'),
    ('\tthing->size = thing->size + 1;\n', '\tif (count)\n\t\tthing->size = thing->size + 1;\n',
     'what it controls skipped'),
    ('\tthing->size = thing->size + 1;\n', '\tif (count > 1)\n\t{\n\t\tthing->size = thing->size + 1;\n\t}\n',
     'what it controls skipped'),
])
def test_a_call_free_if_is_a_guard_to_check_in_the_listing(old, new, what):
    found = steer_lint.lint_text(BEFORE, edit(old, new), addresses={0x1000})[0x1000]
    assert {c for c, *_ in found} == {'guard'} and what in found[0][1]
    assert steer_lint.kind('guard') == 'control: check the listing'
    assert steer_lint.verdict(found) == 'control: check the listing'


def test_an_if_with_a_new_call_is_not_a_guard():
    prelude = '#include "a.h"\nvoid thing_grow(s_thing *thing);'
    before = BEFORE.replace('#include "a.h"', prelude)
    found = classes(before, edit('\tthing->size = thing->size + 1;\n', '\tif (count)\n\t\tthing_grow(thing);\n',
                                 before))
    assert 'guard' not in [c for c, _ in found]


def test_guard_ranks_between_content_and_match_only():
    assert steer_lint.verdict([('helper', '', [], []), ('guard', '', [], [])]) == 'control: check the listing'
    assert steer_lint.verdict([('guard', '', [], []), ('order', '', [], [])]) == 'match only'
    assert steer_lint.verdict([('guard', '', [], []), ('banned', '', [], [])]) == 'banned'


def test_a_guard_fails_the_exit_status_and_is_counted(lint_edit):
    after = edit('\tfor (i = 0;', '\tif (count == 0)\n\t\treturn 0;\n\tfor (i = 0;')
    status, out = lint_edit(BEFORE, after)
    assert status == 1
    assert '0x1000: control: check the listing (1 hunk)' in out
    assert '  control: check the listing: guard: a new if with no new call (an early return)' in out
    assert '0 content, 1 control: check the listing, 0 match only, 0 banned' in out


def test_base_is_compared_from_where_the_branch_left_it(tmp_path, monkeypatch, capsys):
    """Compare against the merge base so the report includes the branch's
    edit to f and excludes main's later edit to g.
    """
    repo = tmp_path / 'repo'
    source = init_source_repo(repo, BEFORE)
    git(repo, 'checkout', '-q', '-b', 'branch')
    git(repo, 'checkout', '-q', 'main')
    source.write_text(edit('\treturn 0;\n}\n', '\tlong zero = 0;\n\treturn zero;\n}\n'))
    git(repo, 'commit', '-q', '-am', 'main moves on')
    git(repo, 'checkout', '-q', 'branch')
    source.write_text(edit('total + thing->size', 'thing->size + total'))
    monkeypatch.setattr(steer_lint, 'ROOT', str(repo))
    monkeypatch.chdir(tmp_path)
    monkeypatch.setattr(steer_lint.sys, 'argv', ['tools/matching/steer_lint.py', '--base', 'main'])
    with pytest.raises(SystemExit):
        steer_lint.main()
    out = capsys.readouterr().out
    assert 'src/x.cpp 0x1000: match only (1 hunk)' in out
    assert '0x2000' not in out  # main's own change to g, which the tip of main would show reversed
    assert '0 content, 0 control: check the listing, 1 match only, 0 banned' in out


def test_a_moved_source_is_compared_with_its_text_in_the_other_folder(tmp_path, monkeypatch, capsys):
    init_source_repo(tmp_path, BEFORE)
    (tmp_path / 'src' / 'ai').mkdir()
    git(tmp_path, 'mv', 'src/x.cpp', 'src/ai/x.cpp')
    (tmp_path / 'src' / 'ai' / 'x.cpp').write_text(edit('total + thing->size', 'thing->size + total'))
    monkeypatch.setattr(steer_lint, 'ROOT', str(tmp_path))
    monkeypatch.setattr(steer_lint.sys, 'argv', ['tools/matching/steer_lint.py'])
    with pytest.raises(SystemExit):
        steer_lint.main()
    out = capsys.readouterr().out
    assert 'src/ai/x.cpp 0x1000: match only (1 hunk)' in out
    assert '0 content, 0 control: check the listing, 1 match only, 0 banned' in out
