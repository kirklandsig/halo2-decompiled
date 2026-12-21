import pytest

import steer_lint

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


def classes(before, after, address=0x1000):
    return [(c, why) for c, why, *_ in steer_lint.lint_text(before, after, addresses={address})[address]]


def edit(old, new, text=BEFORE):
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
    ('long i;', 'volatile long i;', 'banned'),
    ('long i;', 'short i;', 'type'),
    ('total += tags[i].size;', 'total += (long)tags[i].size;', 'cast'),
    ('thing->size = thing->size + 1;', 'thing_grow(thing);', 'helper'),
    ('thing->size = thing->size + 1;', 'invented_call(thing);', 'other'),
])
def test_each_class(old, new, expected):
    text = edit(old, new) if old != '\tif (!thing->flags || thing->size < 4)\n' else edit(old, new)
    found = classes(BEFORE.replace('#include "a.h"', '#include "a.h"\nvoid thing_grow(s_thing *thing);'),
                    text.replace('#include "a.h"', '#include "a.h"\nvoid thing_grow(s_thing *thing);'))
    assert found and found[0][0] == expected, found


def test_a_removed_alias_is_an_inlined_local():
    after = edit('\ts_tag *tags = g_tags;\n', '').replace('tags[i]', 'g_tags[i]')
    assert {c for c, _ in classes(BEFORE, after)} == {'inlined local'}


def test_a_control_restructure_spread_over_hunks_is_control():
    after = edit('\tif (!thing->flags || thing->size < 4)\n\t\treturn 0;\n\tthing->size = thing->size + 1;\n'
                 '\treturn total + thing->size;\n',
                 '\tif (thing->flags && thing->size >= 4)\n\t{\n\t\tthing->size = thing->size + 1;\n'
                 '\t\treturn total + thing->size;\n\t}\n\treturn 0;\n')
    assert classes(BEFORE, after) and all(c in steer_lint.CONTENT or c == 'control' for c, _ in classes(BEFORE, after))


def test_unchanged_functions_and_comments_are_left_out():
    after = edit('long i;', 'long i; // the index (called once)')
    assert steer_lint.lint_text(BEFORE, after) == {}


def test_an_added_include_is_content_and_other_outside_changes_are_read():
    found = steer_lint.lint_text(BEFORE, edit('#include "a.h"\n', '#include "a.h"\n#include "b.h"\n'))
    assert [c for c, *_ in found[None]] == ['include']
    found = steer_lint.lint_text(BEFORE, edit('#include "a.h"\n', '#include "a.h"\nlong g_extra;\n'))
    assert [c for c, *_ in found[None]] == ['other']


def test_verdicts():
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


def test_report_and_exit_status(tmp_path, monkeypatch, capsys):
    old, new = tmp_path / 'old.cpp', tmp_path / 'new.cpp'
    old.write_text(BEFORE)
    new.write_text(edit('total + thing->size', 'thing->size + total'))
    monkeypatch.setattr(steer_lint.sys, 'argv', ['steer_lint.py', '--old', str(old), '--new', str(new)])
    with pytest.raises(SystemExit) as exit_:
        steer_lint.main()
    assert exit_.value.code == 1
    out = capsys.readouterr().out
    assert '0x1000: match only (1 hunk)' in out and 'match only: order' in out and '+ return thing->size + total;' in out
