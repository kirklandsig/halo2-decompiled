"""Pytest checks for the C++ type information used by typed mutations.

Use sample declarations to check expression types and a temporary header
to check how function_context reads a marked function and its includes.
"""
import reduced
from matching.permute import context
from permute_samples import HEADER, sample_context


def test_expr_type_reads_declarations():
    ctx = sample_context()
    types = context.declared_types('\n\tlong *arguments = 0;\n\ts_point *p = 0;\n', ctx)
    assert types == {'thing': 's_thing *', 'index': 'long', 'count': 'short', 'arguments': 'long *',
                     'p': 's_point *'}
    # None covers both a void call, which yields no value, and an unknown expression type.
    for expr, t in [('arguments[1]', 'long'), ('*(short *)&arguments[2]', 'short'), ('thing->point->y', 'short'),
                    ('&thing->value', 'long *'), ('helper(1, 2)', 'long'), ('g_thing->flags', 'word'),
                    ('index != 0', 'bool'), ('(word)index', 'word'), ('index + 1', 'long'), ('store(1, 0)', None),
                    ('mystery->x', None)]:
        assert context.expr_type(expr, types, ctx) == t, expr


def test_field_lookup_stops_at_four_bases_in_either_order():
    text = 'struct A { long value; };\n' + '\n'.join(
        f'struct {child} : {base} {{}};' for child, base in zip('BCDEF', 'ABCDE'))
    for order in ('EF', 'FE'):
        ctx = context.Context(text=text)
        assert {name: ctx.field_type(name, 'value') for name in order} == {'E': 'long', 'F': None}


def test_function_context_reads_the_signature(tmp_path):
    (tmp_path / 'include').mkdir()
    (tmp_path / 'include' / 'thing.h').write_text(HEADER)
    text = '#include "thing.h"\n// @retail 0x1234\nbool __stdcall c_x::f(s_thing *thing, long index)\n{\n\treturn 0;\n}\n'
    start, _ = reduced.find_body(text, 0x1234)
    ctx = context.function_context(text, start, str(tmp_path))
    assert (ctx.params, ctx.returns) == ('s_thing *thing, long index', 'bool')
    assert ctx.field_type('s_thing', 'flags') == 'word'
    assert ctx.field_type(None, 'flags') is None  # an expression of unknown type
