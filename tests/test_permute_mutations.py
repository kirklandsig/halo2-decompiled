"""Check the permuter's C++ rewrites that need no type information.

Run with pytest tests/test_permute_mutations.py. Each mutation returns
a rewritten function body or None when it finds no applicable rewrite.
"""
import random
import re

from matching.permute import mutations, typed_mutations
from permute_samples import rng


def test_swap_operands_commutative():
    out = mutations.mut_swap_operands('\n\tx = a + b;\n', rng())
    assert out == '\n\tx = b + a;\n'
    assert mutations.mut_swap_operands('\n\tx = a - b;\n', rng()) is None
    assert mutations.mut_swap_operands('\n\tx = c * a + b;\n', rng()) is None
    assert mutations.mut_swap_operands('\n\tif (a < b) f();\n', rng()) == '\n\tif (b > a) f();\n'


def test_reorder_independent_only():
    out = mutations.mut_reorder('\n\tlong a = 1;\n\tlong b = 2;\n', rng())
    assert out == '\n\tlong b = 2;\n\tlong a = 1;\n'
    assert mutations.mut_reorder('\n\tlong a = 1;\n\tlong b = a;\n', rng()) is None


def test_shared_constant_becomes_one_local():
    src = '\n\tx = NONE;\n\ty = NONE;\n\treturn x;\n'
    out = mutations.mut_shared_constant(src, rng())
    assert out == '\n\tlong tmp0 = NONE;\n\tx = tmp0;\n\ty = tmp0;\n\treturn x;\n'


def test_shared_constant_uses_its_literal_type():
    out = mutations.mut_shared_constant('\n\ta = 1.0f;\n\tb = 1.0f;\n', rng())
    assert 'real tmp0 = 1.0f;' in out and out.count('1.0f') == 1


def test_shared_constant_ignores_comments_and_strings():
    src = '\n\t// NONE\n\tx = "NONE";\n\ty = NONE;\n\tz = NONE;\n'
    out = mutations.mut_shared_constant(src, rng())
    # NONE remains in the comment, string and initializer. tmp0 has one declaration and two uses.
    assert out.count('NONE') == 3 and out.count('tmp0') == 3
    assert '// NONE' in out and '"NONE"' in out


def test_shared_constant_needs_two_uses_and_skips_array_bounds():
    assert mutations.mut_shared_constant('\n\tx = NONE;\n', rng()) is None
    out = mutations.mut_shared_constant('\n\tchar a[4];\n\tx = 4;\n\ty = 4;\n', rng())
    assert 'char a[4];' in out and 'long tmp0 = 4;' in out


def test_retype_changes_one_declaration():
    out = mutations.mut_retype('\n\tlong a = 1;\n\treturn a;\n', rng())
    assert out != '\n\tlong a = 1;\n\treturn a;\n' and out.endswith('return a;\n')
    assert re.match(r'\n\t(int|short|unsigned long|dword) a = 1;', out)
    assert re.match(r'\n\tbyte c;', mutations.mut_retype('\n\tchar c;\n', rng()))


def test_introduce_and_inline_temp():
    """Check extraction and inlining on separate examples, including a temporary that is reassigned."""
    src = '\n\tlong r = (a + b) & ~3;\n\treturn r;\n'
    out = mutations.mut_introduce_temp(src, rng())
    assert re.search(r'tmp0 = a \+ b;', out) and 'tmp0 & ~3' in out
    inlined = mutations.mut_inline_temp('\n\tlong t = a + b;\n\treturn t;\n', rng())
    assert inlined == '\n\treturn (a + b);\n'
    assert mutations.mut_inline_temp('\n\tlong t = a + b;\n\tt += 1;\n\treturn t;\n', rng()) is None


def test_swap_if_else_negates():
    src = '\n\tif (a == b) {\n\t\tx = 1;\n\t} else {\n\t\tx = 2;\n\t}\n'
    out = mutations.mut_swap_if_else(src, rng())
    assert 'if (a != b)' in out
    assert out.index('x = 2;') < out.index('x = 1;')
    assert mutations.mut_swap_if_else('\n\tif (a) {\n\t\tx = 1;\n\t}\n', rng()) is None


def test_for_while_roundtrip():
    src = '\n\tfor (i = 0; i < 4; i++) {\n\t\tx += i;\n\t}\n'
    w = mutations.mut_for_while(src, rng())
    assert 'while (i < 4) {' in w and w.count('i++;') == 1 and 'for' not in w
    assert mutations.mut_for_while(w, rng()) == src


def test_compound_assignment_both_ways():
    assert mutations.mut_compound('\n\tx += y;\n', rng()) == '\n\tx = x + y;\n'
    assert mutations.mut_compound('\n\tx = x + y;\n', rng()) == '\n\tx += y;\n'
    assert mutations.mut_compound('\n\tx += y + 1;\n', rng()) == '\n\tx = x + (y + 1);\n'


def test_increment_forms():
    assert mutations.mut_increment('\n\ti++;\n', rng()) == '\n\t++i;\n'
    assert mutations.mut_increment('\n\t--i;\n', rng()) == '\n\ti--;\n'
    assert 'for (i = 0; i < 4; ++i)' in mutations.mut_increment('\n\tfor (i = 0; i < 4; i++) {\n', rng())


def test_split_decl_both_ways():
    assert mutations.mut_split_decl('\n\tlong a = b;\n', rng()) == '\n\tlong a;\n\ta = b;\n'
    assert mutations.mut_split_decl('\n\tlong a;\n\ta = b;\n', rng()) == '\n\tlong a = b;\n'


def test_logical_operators_respect_precedence():
    split = mutations._split_logical
    assert split('a && f(b, c) && d[0]', '&&') == ['a', 'f(b, c)', 'd[0]']
    assert split('a >= b && c <= d', '&&') == ['a >= b', 'c <= d']
    assert split('a && b || c', '||') == ['a && b', 'c']
    assert split('a && b || c', '&&') is None
    assert split('x = a && b', '&&') is None
    assert split('x <<= 1 && b', '&&') is None
    assert split('a ? b : c && d', '&&') is None
    assert split('(a && b)', '&&') is None


def test_chain_assign_both_ways():
    out = mutations.mut_chain_assign('\n\ta = b = 0;\n', rng())
    assert out in ('\n\tb = 0;\n\ta = 0;\n', '\n\ta = 0;\n\tb = 0;\n')
    assert mutations.mut_chain_assign('\n\ta = 0;\n\tb = 0;\n', rng()) in ('\n\ta = b = 0;\n', '\n\tb = a = 0;\n')
    assert mutations.mut_chain_assign('\n\ta = b = 300;\n', rng()) is None  # a narrow b could change what a gets
    assert mutations.mut_chain_assign('\n\ta = b = 2;\n', rng()) is None  # a bool b would make a 1
    assert mutations.mut_chain_assign('\n\ta = 0;\n\tb = 1;\n', rng()) is None
    assert mutations.mut_chain_assign('\n\tp = 0;\n\tp->x = 0;\n', rng()) is None  # the second place depends on p


def test_bool_flag_both_ways():
    src = '\n\tif (a && b) {\n\t\tf();\n\t}\n'
    out = mutations.mut_bool_flag(src, rng())
    assert out == '\n\tbool flag0 = false;\n\tif (a)\n\t\tflag0 = b;\n\tif (flag0) {\n\t\tf();\n\t}\n'
    assert mutations.mut_bool_flag(out, rng()) == src
    named = mutations.mut_bool_flag('\n\tbool flag0 = false;\n\tx = 1;\n\tif (a && b) {\n\t}\n', rng())
    assert 'bool flag1 = false;' in named
    folded = '\n\tbool flag0 = false;\n\tif (a || b)\n\t\tflag0 = c;\n\tif (flag0) {\n\t}\n'
    assert mutations.mut_bool_flag(folded, rng()) == '\n\tif ((a || b) && c) {\n\t}\n'
    assert mutations.mut_bool_flag('\n\tif (a && b || c) {\n\t}\n', rng()) is None
    assert mutations.mut_bool_flag('\n\telse\n\tif (a && b) {\n\t}\n', rng()) is None  # the else would own the declaration


def test_or_split_both_ways():
    src = '\n\tif (a || b) {\n\t\tf();\n\t}\n'
    out = mutations.mut_logical_if(src, rng())
    assert out == '\n\tif (a) {\n\t\tf();\n\t} else if (b) {\n\t\tf();\n\t}\n'
    assert mutations.mut_logical_if(out, rng()) == src
    kept = mutations.mut_logical_if('\n\tif (a || b) {\n\t\tf();\n\t} else {\n\t\tg();\n\t}\n', rng())
    assert kept.endswith('} else if (b) {\n\t\tf();\n\t} else {\n\t\tg();\n\t}\n')
    assert mutations.mut_logical_if('\n\tif (a || b) {\n\t\tstatic long n;\n\t}\n', rng()) is None  # a copy would be a new n


def test_and_split_both_ways():
    src = '\n\tif (a && b) {\n\t\tf();\n\t}\n'
    out = mutations.mut_logical_if(src, rng())
    assert out == '\n\tif (a) {\n\t\tif (b) {\n\t\t\tf();\n\t\t}\n\t}\n'
    assert mutations.mut_logical_if(out, rng()) == src
    assert mutations.mut_logical_if('\n\tif (a && b) {\n\t\tf();\n\t} else {\n\t\tg();\n\t}\n', rng()) is None
    nested_else = '\n\tif (a) {\n\t\tif (b) {\n\t\t\tf();\n\t\t} else {\n\t\t\tg();\n\t\t}\n\t}\n'
    assert mutations.mut_logical_if(nested_else, rng()) is None


def test_ternary_both_ways():
    src = '\n\tx = a < b ? 1 : 0;\n'
    out = mutations.mut_ternary(src, rng())
    assert out == '\n\tif (a < b)\n\t\tx = 1;\n\telse\n\t\tx = 0;\n'
    assert mutations.mut_ternary(out, rng()) == src
    braced = '\n\tif (a) {\n\t\tx = NONE;\n\t} else {\n\t\tx = 2;\n\t}\n'
    assert mutations.mut_ternary(braced, rng()) == '\n\tx = a ? NONE : 2;\n'
    assert mutations.mut_ternary('\n\ty = x = a ? 1 : 0;\n', rng()) is None  # the condition would be 'x = a'
    assert mutations.mut_ternary('\n\tx = a ? 1 : b;\n', rng()) is None
    assert mutations.mut_ternary('\n\tx = a ? -1 : 0x80000000;\n', rng()) is None  # -1 would become unsigned
    assert mutations.mut_ternary('\n\tif (a)\n\t\tx = 1;\n\telse\n\t\ty = 2;\n', rng()) is None


def test_swapping_branches_negates_the_whole_pointer_member():
    body = 'if (p->ready) { yes(); } else { no(); }'
    assert mutations.mut_swap_if_else(body, rng()) == 'if (!(p->ready)) { no(); } else { yes(); }'
    assert mutations.mut_swap_ternary('return p->ready ? a : b;', rng()) == 'return !(p->ready) ? b : a;'


def test_swap_ternary_negates():
    assert mutations.mut_swap_ternary('\n\tx = a == b ? c : d;\n', rng()) == '\n\tx = a != b ? d : c;\n'
    assert mutations.mut_swap_ternary('\n\treturn !f ? 1 : 2;\n', rng()) == '\n\treturn f ? 2 : 1;\n'
    assert mutations.mut_swap_ternary('\n\ty = x = a ? c : d;\n', rng()) is None


def test_call_arguments_ignore_parentheses_and_commas_in_literals_and_comments():
    for arg in ['")"', "'('", 'a /* ), */', 'g("(", b)']:
        text = f'f({arg}, x);'
        spans, end = mutations._call_args(text, 1)
        assert [text[a:b] for a, b in spans] == [arg, ' x']
        assert text[end:] == ';'
    assert mutations._call_args('f(")", x', 1) is None


def test_swap_args_trades_two_arguments():
    swap = mutations.mut_swap_args
    seen = {swap('\n\tf(a, 0x2a, b);\n', random.Random(s)) for s in range(60)}
    swaps = {'\n\tf(0x2a, a, b);\n', '\n\tf(b, 0x2a, a);\n', '\n\tf(a, b, 0x2a);\n'}
    rotations = {'\n\tf(0x2a, b, a);\n', '\n\tf(b, a, 0x2a);\n'}      # an argument moved two places
    assert seen == swaps | rotations
    assert swap('\n\tf( a , b );\n', rng()) == '\n\tf( b , a );\n'
    assert swap('\n\tf("a,b", c);\n', rng()) == '\n\tf(c, "a,b");\n'
    nested = {swap('\n\tf(g(a, b), c);\n', random.Random(s)) for s in range(60)}
    assert nested == {'\n\tf(c, g(a, b));\n', '\n\tf(g(b, a), c);\n'}
    assert swap('\n\tf(a, a);\n', rng()) is None and swap('\n\tf(a);\n', rng()) is None
    assert swap('\n\tif (a, b) return (c, d);\n', rng()) is None
    assert swap('\n\t// f(a, b)\n\tx = 1;\n', rng()) is None  # a comment is not a call


def test_volatile_forms_both_ways():
    """Toggle volatile on individual loads and stores, then on the type a pointer points to."""
    access = mutations.mut_volatile_access
    assert access('\n\tlong x = p->f;\n', rng()) == '\n\tlong x = *(volatile long *)&p->f;\n'
    assert access('\n\tlong x = *(volatile long *)&p->f;\n', rng()) == '\n\tlong x = p->f;\n'
    assert access('\n\treal v = g_4cf478;\n', rng()) == '\n\treal v = *(volatile real *)&g_4cf478;\n'
    assert access('\n\te->pending = true;\n', rng()) == '\n\t*(volatile bool *)&e->pending = true;\n'
    assert access('\n\t*(volatile bool *)&e->pending = true;\n', rng()) == '\n\te->pending = true;\n'
    assert access('\n\tlong x = f(p);\n', rng()) is None
    pointer = mutations.mut_volatile_pointer
    assert pointer('\n\ts_slot *h = g[type];\n', rng()) == '\n\ts_slot volatile *h = g[type];\n'
    assert pointer('\n\ts_slot volatile *h = g[type];\n', rng()) == '\n\ts_slot *h = g[type];\n'
    assert pointer('\n\ts_slot const *h = g[type];\n', rng()) == '\n\ts_slot volatile const *h = g[type];\n'
    assert pointer('\n\treturn *p = 3;\n', rng()) is None


IDIOMS = '''
	if (a && b) {
		x = c ? 1 : 0;
	}
	if (a || d) {
		y = z = 0;
	}
	return x ? y : z;
'''


def test_idiom_mutations_keep_the_body_balanced():
    """Check that mutate's default untyped edits on IDIOMS keep brace and parenthesis counts balanced.

    Sample 200 seeds and require more than 20 distinct rewrites.
    """
    seen = set()
    for seed in range(200):
        out = typed_mutations.mutate(IDIOMS, random.Random(seed))
        if out is not None:
            seen.add(out)
            assert out.count('{') == out.count('}') and out.count('(') == out.count(')')
    assert len(seen) > 20


def test_inline_temp_counts_the_name_even_in_a_body_with_percent_formats():
    formats = '    log("' + 'x%s ' * 100 + '");\n'
    source = formats + '    long value = 3;\n    return value;'
    assert mutations.mut_inline_temp(source, rng()) == formats + '    return 3;'
    assert mutations.mut_inline_temp(source.replace('return value;', 'return value + value;'), rng()) is None
