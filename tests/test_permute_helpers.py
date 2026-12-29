"""Check that C++ helper rewrites in matching.permute preserve types and
observable effects, including calls, writes and volatile reads. Removing
an alias must preserve the address it captured.

Run with pytest tests/test_permute_helpers.py. The declarations in
permute_samples.HEADER supply the types and helper definitions.
"""
import pytest

from matching.permute import context
from matching.permute.helpers import mut_existing_helper as rewrite, mut_inline_helper
from matching.permute.typed_mutations import mut_remove_alias as remove_alias
from permute_samples import HEADER, PARAMS, outputs, rng, sample_context


@pytest.mark.parametrize('text', ['"doubled(index)"', '/* doubled(index) */', '// doubled(index)'])
def test_inline_helper_ignores_quoted_and_commented_calls(text):
    assert mut_inline_helper(text, rng(), sample_context()) is None


@pytest.mark.parametrize('op, comparison', [('<<=', '<='), ('>>=', '>=')])
def test_macro_arguments_must_not_assign_with_a_shift(op, comparison):
    ctx = context.Context(text='#define NEXT(x) ((x) + 1)')
    assert rewrite(f'return (x {op} 1) + 1;', rng(), ctx) is None
    expr = f'(x {comparison} 1)'
    assert rewrite(f'return {expr} + 1;', rng(), ctx) == f'return NEXT({expr});'


@pytest.mark.parametrize('op', ['*', '&', '-', '+', '!', '~'])
def test_macro_expansion_keeps_a_cast_before_a_unary_operator(op):
    ctx = context.Context(text=f'#define CAST(t, x) ((t){op}x)')
    assert rewrite('return CAST(long, p);', rng(), ctx) == f'return ((long){op}p);'


def check_inlining_safety(ctx):
    # Inlining doubled would evaluate index + 1 twice. Only plain names and literals may be repeated.
    assert mut_inline_helper('\n\treturn doubled(index + 1);\n', rng(), ctx) is None
    # first ignores its second parameter. Inlining it would drop the call to helper.
    assert mut_inline_helper('\n\treturn first(index, helper(index, count));\n', rng(), ctx) is None
    # The inliner casts arguments to their parameter types and skips reference parameters.
    assert mut_inline_helper('\n\treturn by_ref(index);\n', rng(), ctx) is None
    # mut_inline_helper searches only the caller's source file (own). doubled is in a header here.
    assert mut_inline_helper('\n\treturn doubled(index);\n', rng(),
                             context.Context(PARAMS, 'long', HEADER,
                                             own='static inline long other(long a) { return a; }\n')) is None
    # both uses &&. Inlining it could skip the call to helper when index is zero.
    assert mut_inline_helper('\n\treturn both(index, helper(index, count));\n', rng(), ctx) is None
    # two definitions of one name: the call might be the other overload
    assert mut_inline_helper('\n\treturn sq(index);\n', rng(), ctx) is None
    # doubled(v) reads volatile v once. Inlining it would read v twice.
    assert mut_inline_helper('\n\tvolatile long v = index;\n\treturn doubled(v);\n', rng(), ctx) is None
    # a member function of the same name is not the helper
    assert mut_inline_helper('\n\treturn thing->doubled(index);\n', rng(), ctx) is None
    # The caller's local g_scale would hide the global that scaled reads.
    assert mut_inline_helper('\n\tlong g_scale = 2;\n\treturn scaled(index) + g_scale;\n', rng(), ctx) is None
    # The inliner skips helpers with comments in the return expression. Here the comment mentions unused b.
    commented = context.Context(PARAMS, 'long', HEADER + 'static inline long pick(long a, long b) { return a /* b */; }\n')
    assert mut_inline_helper('\n\treturn pick(index, helper(index, count));\n', rng(), commented) is None


def check_helper_substitution(ctx):
    # Introducing a call must preserve operand order, precedence and argument types.
    # The stores must not change a later argument read. Expanding a call must not repeat a side effect.
    assert rewrite('\n\tvector3f v;\n\treal d = v.k * v.k + v.j * v.j + v.i * v.i;\n\treturn (long)d;\n', rng(), ctx) is None
    assert rewrite('\n\tvector3f v;\n\treturn (long)(2 * v.i * v.i + v.j * v.j + v.k * v.k);\n', rng(), ctx) is None
    assert rewrite('\n\treturn ((s_entry *)g_pool->data)[helper(index, 0) & 0xffff].thing->value;\n', rng(), ctx) is None
    assert rewrite('\n\tvector3f v;\n\tv.i = index * v.i;\n\tv.j = index * v.j;\n\tv.k = index * v.k;\n\treturn 0;\n', rng(),
                   ctx) is None
    assert rewrite('\n\tvector3f v;\n\treal *s = &v.i;\n\tv.i = *s * v.i;\n\tv.j = *s * v.j;\n\tv.k = *s * v.k;\n\treturn 0;\n',
                   rng(), ctx) is None
    assert rewrite('\n\tvector3f v;\n\tvector3f w;\n\tvector3f_scale(&v, (real)helper(index, 0), &w);\n\treturn 0;\n', rng(),
                   ctx) is None
    # mut_inline_helper handles single-expression helpers in the caller's file.
    # With own='', dot3f comes from a header, so mut_existing_helper expands it and casts the result.
    assert rewrite('\n\tvector3f v;\n\treturn (long)dot3f(&v, &v);\n', rng(), ctx) is None
    assert rewrite('\n\tvector3f v;\n\treturn (long)dot3f(&v, &v);\n', rng(), context.Context(PARAMS, 'long', HEADER, own='')) == \
        '\n\tvector3f v;\n\treturn (long)((real)(v.i * v.i + v.j * v.j + v.k * v.k));\n'
    # arguments named like the other parameters are substituted once, not again
    assert rewrite('\n\tvector3f a;\n\tvector3f b;\n\treturn (long)dot3f(&b, &a);\n', rng(),
                   context.Context(PARAMS, 'long', HEADER, own='')) == \
        '\n\tvector3f a;\n\tvector3f b;\n\treturn (long)((real)(b.i * a.i + b.j * a.j + b.k * a.k));\n'
    # a local named like a global the helper's code reads: the two would read different things
    listed = context.Context(PARAMS, 'long', HEADER + 'extern long *g_list;\nstatic inline long list_at(long i) { return g_list[i]; }\n')
    assert rewrite('\n\treturn g_list[index];\n', rng(), listed) == '\n\treturn list_at(index);\n'
    assert rewrite('\n\tlong g_list[4];\n\treturn g_list[index];\n', rng(), listed) is None
    assert rewrite('\n\ts_pool *g_pool = 0;\n\treturn ENTRY_GET(index)->value;\n', rng(), ctx) is not None  # a macro reads it here too


def check_alias_lifetime(ctx):
    # #1064: Removing an alias must preserve the address it captures.
    # The loop changes thing before the next iteration. The next case changes index through an earlier pointer.
    # Also skip indices with side effects, declarations controlled by an unbraced if and names in comments.
    assert remove_alias('\n\tlong *value = &thing->value;\n\twhile (count--)\n\t{\n\t\tstore(*value, true);\n\t\tthing = g_thing;\n\t}\n'
                        '\treturn 0;\n', rng(), ctx) is None
    taken = '\n\tlong *at = &index;\n\tlong *value = &thing->point[index].x;\n\t*at = 0;\n\treturn *value;\n'
    assert all('long *value' in out for out in outputs(remove_alias, taken))  # 'at' may go ('index = 0;'), 'value' stays
    assert remove_alias('\n\tlong *value = &thing->point[index++].x;\n\tstore(*value, true);\n\treturn *value;\n', rng(), ctx) is None
    assert remove_alias('\n\tlong *value = &thing->point[helper(index, 0)].x;\n\tstore(*value, true);\n\treturn *value;\n', rng(),
                        ctx) is None
    assert remove_alias('\n\tif (index)\n\t\tlong *value = &thing->value;\n\treturn *value;\n', rng(), ctx) is None
    assert remove_alias('\n\tlong *value = &thing->value;\n\t// value: the count\n\treturn *value;\n', rng(), ctx) is None


def check_unbraced_statements(ctx):
    # #1064: An unbraced if or loop controls just one statement. Replacing a call with three
    # stores, or three stores with a call, would change which stores it controls.
    assert rewrite('\n\tvector3f v;\n\tvector3f w;\n\treal s = 2.0f;\n\tif (index)\n\t\tvector3f_scale(&v, s, &w);\n\treturn 0;\n',
                   rng(), ctx) is None
    assert rewrite('\n\tvector3f v;\n\tvector3f w;\n\treal s = 2.0f;\n\twhile (index--)\n\t\tvector3f_scale(&v, s, &w);\n'
                   '\treturn 0;\n', rng(), ctx) is None
    assert rewrite('\n\tvector3f v;\n\treal s = 2.0f;\n\tif (index)\n\t\tv.i = s * v.i;\n\tv.j = s * v.j;\n\tv.k = s * v.k;\n'
                   '\treturn 0;\n', rng(), ctx) is None


def check_argument_conversions_and_reads(ctx):
    # #1064: Passing 0.3 to vector3f_scale converts double to real (float) before multiplication.
    # Introducing the call would add that conversion. Expanding it must preserve the conversion.
    assert rewrite('\n\tvector3f v;\n\tv.i = 0.3 * v.i;\n\tv.j = 0.3 * v.j;\n\tv.k = 0.3 * v.k;\n\treturn 0;\n', rng(), ctx) is None
    assert rewrite('\n\tvector3f v;\n\tvector3f w;\n\tvector3f_scale(&v, 0.3, &w);\n\treturn 0;\n', rng(), ctx) == \
        '\n\tvector3f v;\n\tvector3f w;\n\tw.i = ((real)0.3) * v.i;\n\tw.j = ((real)0.3) * v.j;\n\tw.k = ((real)0.3) * v.k;\n\treturn 0;\n'
    # #1064: is_positive and above take long. x + y has type real, whereas index + 1 has type long.
    assert rewrite('\n\treal x = 1.0f;\n\treal y = 2.0f;\n\treturn (x + y) > 0;\n', rng(), ctx) is None
    assert outputs(rewrite, '\n\treturn (index + 1) > 0;\n') == {
        '\n\treturn is_positive((index + 1));\n',
        '\n\treturn above((index + 1), 0);\n',
    }
    # #1064: Replacing v + v with doubled(v) would reduce two volatile reads to one.
    assert rewrite('\n\tvolatile long v = index;\n\treturn v + v;\n', rng(), ctx) is None
    assert rewrite('\n\tlong v = index;\n\treturn v + v;\n', rng(), ctx) == '\n\tlong v = index;\n\treturn doubled(v);\n'


def check_macro_expansion_and_visibility(ctx):
    # #1064: a macro expands as the preprocessor does, no parentheses added; tokens stay apart
    assert rewrite('\n\treturn TWICE_OF(index + 1);\n', rng(), ctx) == '\n\treturn index + 1 * 2;\n'
    assert rewrite('\n\treturn -NEGATED(index);\n', rng(), ctx) == '\n\treturn - -index;\n'
    assert '\n\treturn - -index;\n' in outputs(rewrite, '\n\treturn NEGATED(-index);\n')
    # #1064: Ignore a match for dot3f inside a comment.
    assert rewrite('\n\tvector3f v;\n\t// v.i * v.i + v.j * v.j + v.k * v.k\n\treturn 0;\n', rng(), ctx) is None
    # dot3f has no declaration before the caller's simulated start in HEADER.
    late = context.Context(PARAMS, 'long', HEADER, start=HEADER.index('union vector3f'))
    assert rewrite('\n\tvector3f v;\n\treal d = v.i * v.i + v.j * v.j + v.k * v.k;\n\treturn (long)d;\n', rng(), late) is None


def test_helpers_preserve_evaluation_and_types():
    ctx = sample_context()
    check_inlining_safety(ctx)
    check_helper_substitution(ctx)
    check_alias_lifetime(ctx)
    check_unbraced_statements(ctx)
    check_argument_conversions_and_reads(ctx)
    check_macro_expansion_and_visibility(ctx)
