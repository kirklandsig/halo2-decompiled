"""Check type-aware C++ rewrites against the declarations in permute_samples.HEADER.

Start with CASES for examples. test_typed_mutation_gives_the_intended_rewrites
compares the distinct results over 40 seeds with each case's expected set.
See test_typed_mutations_leave_alone_what_they_must for rewrites to decline.

Run with pytest tests/test_permute_typed_mutations.py. Only the final syntax
check needs the Xbox SDK. The first two tests exercise the default mutation
selection, which uses the untyped mutations.
"""
import random

import pytest

import build
from matching.permute import context, helpers, mutations, typed_mutations
from permute_samples import HEADER, PARAMS, body, outputs, parses, rng, sample_context


def test_mutate_favors_the_edits_that_worked_before():
    """Check that mutate frequently picks the heavily weighted argument swap.

    The swap has weight 6. Require it in over a quarter of 300 single-edit trials.
    """
    body = '\n\tlong a = 1;\n\tlong b = 2;\n\tx = a + b;\n\tf(a, b);\n'
    firsts = [typed_mutations.mutate(body, random.Random(s), count=1) for s in range(300)]
    swapped = sum(1 for out in firsts if out is not None and 'f(b, a);' in out)
    assert swapped > 300 * 0.25


def test_mutate_is_deterministic_and_valid_looking():
    b = body()
    first = [typed_mutations.mutate(b, random.Random(7)) for _ in range(3)]
    assert first[0] == first[1] == first[2] and first[0] != b
    for seed in range(30):
        out = typed_mutations.mutate(b, random.Random(seed))
        # Introducing a temporary can remove parentheses. Compare opening and closing
        # counts within the result, ignoring comments and literals.
        if out is not None:
            code = mutations._code_only(out)
            assert code.count('{') == code.count('}') and code.count('(') == code.count(')')


# Each case gives a mutation, an input body and the set of distinct rewrites expected over 40 seeds.
# An empty set means the mutation must decline every time. The SDK test checks each input and
# result as the body of a long function with PARAMS after HEADER.
CASES = [
    (typed_mutations.mut_reorder_fields, '\n\tthing->value = 0;\n\tthing->count = 1;\n\treturn 0;\n',
     {'\n\tthing->count = 1;\n\tthing->value = 0;\n\treturn 0;\n'}),
    (typed_mutations.mut_move_statement, '\n\tthing->value = 0;\n\tthing->count = 1;\n\tindex = 2;\n\treturn 0;\n',
     {'\n\tthing->count = 1;\n\tindex = 2;\n\tthing->value = 0;\n\treturn 0;\n',
      '\n\tindex = 2;\n\tthing->value = 0;\n\tthing->count = 1;\n\treturn 0;\n'}),
    (typed_mutations.mut_hoist_argument, '\n\tstore(thing->value, index != 0);\n\treturn 0;\n',
     {'\n\tlong tmp0 = thing->value;\n\tstore(tmp0, index != 0);\n\treturn 0;\n',
      '\n\tbool tmp0 = index != 0;\n\tstore(thing->value, tmp0);\n\treturn 0;\n'}),
    (typed_mutations.mut_hoist_argument, '\n\tif (index)\n\t\tstore(helper(index, count), true);\n\treturn 0;\n',
     {'\n\tif (index)\n\t{\n\t\tlong tmp0 = helper(index, count);\n\t\tstore(tmp0, true);\n\t}\n\treturn 0;\n'}),
    (typed_mutations.mut_inline_local, '\n\tshort s = thing->count;\n\tstore(s, true);\n\treturn 0;\n',
     {'\n\tstore(thing->count, true);\n\treturn 0;\n'}),
    (typed_mutations.mut_inline_local, '\n\tshort s = thing->value;\n\tstore(s, true);\n\treturn 0;\n',
     {'\n\tstore((short)thing->value, true);\n\treturn 0;\n'}),
    (typed_mutations.mut_cache_field,
     '\n\tstore(thing->value, true);\n\tstore(thing->value + 1, false);\n\tthing->value = 0;\n\treturn thing->value;\n',
     {'\n\tlong tmp0 = thing->value;\n\tstore(tmp0, true);\n\tstore(tmp0 + 1, false);\n\tthing->value = 0;\n'
      '\treturn thing->value;\n'}),
    (typed_mutations.mut_uncache_field, '\n\tword flags = thing->flags;\n\tif (flags & 1)\n\t\tstore(index, (flags & 2) != 0);\n'
                                '\treturn 0;\n',
     {'\n\tif (thing->flags & 1)\n\t\tstore(index, (thing->flags & 2) != 0);\n\treturn 0;\n'}),
    (typed_mutations.mut_zero_compare, '\n\tif (index && !count)\n\t\treturn 1;\n\treturn 0;\n',
     {'\n\tif (index != 0 && !count)\n\t\treturn 1;\n\treturn 0;\n',
      '\n\tif (index && count == 0)\n\t\treturn 1;\n\treturn 0;\n'}),
    (typed_mutations.mut_zero_compare, '\n\tif (index != 0 || (count & 3) == 0)\n\t\treturn 1;\n\treturn 0;\n',
     {'\n\tif (index || (count & 3) == 0)\n\t\treturn 1;\n\treturn 0;\n',
      '\n\tif (index != 0 || !(count & 3))\n\t\treturn 1;\n\treturn 0;\n'}),
    (typed_mutations.mut_zero_compare, '\n\tbool ok = test(index);\n\tthing->ready = test(count) != 0;\n\treturn ok;\n',
     {'\n\tbool ok = test(index) != 0;\n\tthing->ready = test(count) != 0;\n\treturn ok;\n',
      '\n\tbool ok = test(index);\n\tthing->ready = test(count);\n\treturn ok;\n'}),
    (typed_mutations.mut_early_return, '\n\tlong result = 0;\n\tif (index)\n\t{\n\t\tresult = 1;\n\t}\n\treturn result;\n',
     {'\n\tlong result = 0;\n\tif (index)\n\t{\n\t\treturn 1;\n\t}\n\treturn result;\n'}),
    (typed_mutations.mut_early_return, '\n\tlong result;\n\tif (index)\n\t{\n\t\tresult = 1;\n\t\tgoto done;\n\t}\n\tresult = 2;\n'
                               'done:\n\treturn result;\n',
     {'\n\tlong result;\n\tif (index)\n\t{\n\t\treturn 1;\n\t}\n\tresult = 2;\ndone:\n\treturn result;\n',
      '\n\tlong result;\n\tif (index)\n\t{\n\t\tresult = 1;\n\t\tgoto done;\n\t}\n\treturn 2;\ndone:\n\treturn result;\n'}),
    (typed_mutations.mut_early_return, '\n\tlong result = 0;\n\tif (index)\n\t{\n\t\treturn 1;\n\t}\n\tresult = 2;\n\treturn result;\n',
     {'\n\tlong result = 0;\n\tif (index)\n\t{\n\t\tresult = 1;\n\t}\n\telse\n\t{\n\t\tresult = 2;\n\t}\n'
      '\treturn result;\n',
      '\n\tlong result = 0;\n\tif (index)\n\t{\n\t\treturn 1;\n\t}\n\treturn 2;\n\treturn result;\n'}),
    (typed_mutations.mut_volatile_local, '\n\tlong a = index;\n\ts_point *p = thing->point;\n\treturn a + p->x;\n',
     {'\n\tvolatile long a = index;\n\ts_point *p = thing->point;\n\treturn a + p->x;\n',
      '\n\tlong a = index;\n\ts_point *volatile p = thing->point;\n\treturn a + p->x;\n'}),
    # Remove volatile from the local itself. Leave the pointed-to type for mut_volatile_pointer.
    (typed_mutations.mut_volatile_local, '\n\tvolatile long a = index;\n\ts_point volatile *volatile p = 0;\n\treturn a;\n',
     {'\n\tlong a = index;\n\ts_point volatile *volatile p = 0;\n\treturn a;\n',
      '\n\tvolatile long a = index;\n\ts_point volatile *p = 0;\n\treturn a;\n'}),
    (typed_mutations.mut_retype_wide, '\n\tshort s = count;\n\treturn s;\n',
     {'\n\tword s = count;\n\treturn s;\n', '\n\tchar s = count;\n\treturn s;\n'}),
    (typed_mutations.mut_retype_wide, '\n\tword w = count;\n\treturn w;\n',
     {'\n\tshort w = count;\n\treturn w;\n', '\n\tbyte w = count;\n\treturn w;\n', '\n\tdword w = count;\n\treturn w;\n'}),
    (typed_mutations.mut_recast, '\n\treturn *(short *)&index;\n',
     {'\n\treturn *(word *)&index;\n', '\n\treturn *(char *)&index;\n', '\n\treturn *(long *)&index;\n'}),
    (typed_mutations.mut_redundant_cast, '\n\tstore((long)index, true);\n\treturn 0;\n', {'\n\tstore(index, true);\n\treturn 0;\n'}),
    (typed_mutations.mut_redundant_cast, '\n\tstore(index, true);\n\treturn 0;\n', {'\n\tstore((long)index, true);\n\treturn 0;\n'}),
    (typed_mutations.mut_do_while, '\n\twhile (index > 0)\n\t{\n\t\tindex--;\n\t}\n\treturn index;\n',
     {'\n\tif (index > 0)\n\t{\n\t\tdo\n\t\t{\n\t\t\tindex--;\n\t\t} while (index > 0);\n\t}\n\treturn index;\n'}),
    (typed_mutations.mut_single_exit, '\n\tif (index)\n\t\treturn 1;\n\treturn index + 2;\n',
     {'\n\tlong result;\n\tif (index)\n\t\treturn 1;\n\tresult = index + 2;\n\treturn result;\n'}),
    (helpers.mut_inline_helper, '\n\treturn doubled(index) + has_flags(thing, 4);\n',
     {'\n\treturn ((long)(((long)index) + ((long)index))) + has_flags(thing, 4);\n',
      '\n\treturn doubled(index) + ((bool)((((s_thing *)thing)->flags & ((word)4)) != 0));\n'}),
    # the argument keeps the conversion to the parameter's type (here the truncation to short)
    (helpers.mut_inline_helper, '\n\treturn twice(index);\n', {'\n\treturn ((long)(((short)index) + ((short)index)));\n'}),
    # a parameter named like a member: only the parameter is replaced, not '->flags'
    (helpers.mut_inline_helper, '\n\treturn any_flags(thing, 4);\n',
     {'\n\treturn ((bool)((((s_thing *)thing)->flags & ((word)4)) != 0));\n'}),
    # an unused parameter whose argument is a name: nothing is lost
    (helpers.mut_inline_helper, '\n\treturn first(index, count);\n', {'\n\treturn ((long)(((long)index)));\n'}),
    # a PRIVATE helper (intended for use in its own file, with PRIVATE defined empty) is inlined too
    (helpers.mut_inline_helper, '\n\treturn halved(index);\n', {'\n\treturn ((real)(((real)index) * 0.5f));\n'}),
    # 'v>limit' reads limit (once), though '>' comes right before it
    (helpers.mut_inline_helper, '\n\treturn above(index, helper(index, count));\n',
     {'\n\treturn ((bool)(((long)index)>((long)(helper(index, count)))));\n'}),
    # pointer aliases of parameters and fields, read through '*', and a reference to an element of a field's array
    (typed_mutations.mut_remove_alias, '\n\tlong const *reference = &index;\n\tif (*reference != NONE)\n\t\treturn helper(*reference, count);\n\treturn 0;\n',
     {'\n\tif (index != NONE)\n\t\treturn helper(index, count);\n\treturn 0;\n'}),
    (typed_mutations.mut_remove_alias, '\n\ts_thing *const *reference = &thing;\n\treturn helper((*reference)->value, count);\n',
     {'\n\treturn helper(thing->value, count);\n'}),
    # 'if (*value)': the if's own parentheses stay
    (typed_mutations.mut_remove_alias, '\n\tlong *value = &thing->value;\n\tif (*value)\n\t\treturn 1;\n\treturn 0;\n',
     {'\n\tif (thing->value)\n\t\treturn 1;\n\treturn 0;\n'}),
    # store could change the pointer in thing->point. Recomputing point[0] after the call
    # could reach a different object, so the reference must stay.
    (typed_mutations.mut_remove_alias, '\n\ts_point &point = thing->point[0];\n\tstore(point.x, true);\n\treturn point.y;\n',
     set()),
    (typed_mutations.mut_remove_alias, '\n\tlong *value = &thing->value;\n\tstore(*value, true);\n\treturn helper(*value, 0);\n',
     {'\n\tstore(thing->value, true);\n\treturn helper(thing->value, 0);\n'}),
    # an existing helper's expression, in its operand order -> the helper; a macro both ways
    (helpers.mut_existing_helper, '\n\tvector3f v;\n\treal d = v.i * v.i + v.j * v.j + v.k * v.k;\n\treturn (long)d;\n',
     {'\n\tvector3f v;\n\treal d = dot3f(&v, &v);\n\treturn (long)d;\n'}),
    (helpers.mut_existing_helper, '\n\treturn ((s_entry *)g_pool->data)[index & 0xffff].thing->value;\n',
     {'\n\treturn ENTRY_GET(index)->value;\n'}),
    (helpers.mut_existing_helper, '\n\treturn ENTRY_GET(index)->value;\n',
     {'\n\treturn ((s_entry *)g_pool->data)[index & 0xffff].thing->value;\n'}),
    # an existing helper's stores through its pointer parameters <-> the call
    (helpers.mut_existing_helper, '\n\tvector3f v;\n\treal s = 2.0f;\n\tv.i = s * v.i;\n\tv.j = s * v.j;\n\tv.k = s * v.k;\n\treturn 0;\n',
     {'\n\tvector3f v;\n\treal s = 2.0f;\n\tvector3f_scale(&v, s, &v);\n\treturn 0;\n'}),
    (helpers.mut_existing_helper, '\n\tvector3f v;\n\tvector3f w;\n\treal s = 2.0f;\n\tvector3f_scale(&v, s, &w);\n\treturn 0;\n',
     {'\n\tvector3f v;\n\tvector3f w;\n\treal s = 2.0f;\n\tw.i = s * v.i;\n\tw.j = s * v.j;\n\tw.k = s * v.k;\n\treturn 0;\n'}),
    (typed_mutations.mut_test_field_bit, '\n\tif (thing->ready && !g_thing->ready)\n\t\treturn 1;\n\treturn 0;\n',
     {'\n\tif (TEST_FIELD_BIT(thing->ready) && !g_thing->ready)\n\t\treturn 1;\n\treturn 0;\n',
      '\n\tif (thing->ready && !TEST_FIELD_BIT(g_thing->ready))\n\t\treturn 1;\n\treturn 0;\n'}),
    (typed_mutations.mut_test_field_bit, '\n\twhile (TEST_FIELD_BIT(thing->ready))\n\t\tindex++;\n\treturn index;\n',
     {'\n\twhile (thing->ready)\n\t\tindex++;\n\treturn index;\n'}),
    (typed_mutations.mut_name_test, '\n\tif (index > 0 && thing)\n\t\treturn 1;\n\treturn 0;\n',
     {'\n\tbool test0 = index > 0 && thing;\n\tif (test0)\n\t\treturn 1;\n\treturn 0;\n'}),
    (typed_mutations.mut_name_test, '\n\tbool test0 = index > 0;\n\tif (test0)\n\t{\n\t\treturn 1;\n\t}\n\treturn 0;\n',
     {'\n\tif (index > 0)\n\t{\n\t\treturn 1;\n\t}\n\treturn 0;\n'}),
    (typed_mutations.mut_narrow_scope, '\n\tlong total = 0;\n\tif (thing)\n\t{\n\t\ttotal = thing->value;\n\t\tindex = total;\n'
     '\t}\n\treturn index;\n',
     {'\n\tif (thing)\n\t{\n\t\tlong total = 0;\n\t\ttotal = thing->value;\n\t\tindex = total;\n\t}\n\treturn index;\n'}),
    (typed_mutations.mut_narrow_scope, '\n\tlong x = 0;\n\tif (thing) { use(x); }\n',
     {'\n\tif (thing) { long x = 0; use(x); }\n'}),
]


@pytest.mark.parametrize('mut, body, expected', CASES, ids=[f'{c[0].__name__}-{k}' for k, c in enumerate(CASES)])
def test_typed_mutation_gives_the_intended_rewrites(mut, body, expected):
    assert parses(body)
    assert outputs(mut, body) == expected


def test_typed_mutations_cover_every_one():
    assert {c[0] for c in CASES} == set(typed_mutations.TYPED_MUTATIONS)
    assert not set(typed_mutations.TYPED_MUTATIONS) & set(mutations.MUTATIONS)


def test_do_while_round_trip():
    body = '\n\twhile (index > 0)\n\t{\n\t\tindex--;\n\t}\n\treturn index;\n'
    do_while_body = typed_mutations.mut_do_while(body, rng(), sample_context())
    assert typed_mutations.mut_do_while(do_while_body, rng(), sample_context()) == body


def test_typed_mutations_leave_alone_what_they_must():
    ctx = sample_context()
    # Skip dependent field accesses, pairs of calls and declarations handled by mut_reorder.
    assert typed_mutations.mut_reorder_fields('\n\tthing->value = 0;\n\tindex = thing->value;\n', rng(), ctx) is None
    assert typed_mutations.mut_reorder_fields('\n\tstore(thing->value, true);\n\tstore(thing->value, false);\n', rng(),
                                      ctx) is None
    assert typed_mutations.mut_reorder_fields('\n\tlong a = 1;\n\tlong b = 2;\n', rng(), ctx) is None
    # Neither assignment can move past the read. The next case keeps two calls in order.
    assert typed_mutations.mut_move_statement('\n\tindex = 1;\n\tthing->value = index;\n\tindex = 2;\n', rng(), ctx) is None
    assert typed_mutations.mut_move_statement('\n\tstore(index, true);\n\tthing->value = 0;\n\tstore(index, false);\n', rng(),
                                      ctx) is None
    # an argument whose type nothing declares, and trivial ones
    assert typed_mutations.mut_hoist_argument('\n\tstore(unknown->field, true);\n', rng(), ctx) is None
    assert typed_mutations.mut_hoist_argument('\n\tstore(index, true);\n', rng(), ctx) is None
    # mut_inline_temp already handles long temporaries, so mut_inline_local skips this declaration.
    assert typed_mutations.mut_inline_local('\n\tlong t = index + 1;\n\treturn t;\n', rng(), ctx) is None
    # Returning from inside the loop would skip any remaining iterations.
    assert typed_mutations.mut_early_return('\n\tlong result = 0;\n\twhile (index)\n\t{\n\t\tresult = 1;\n\t}\n'
                                    '\treturn result;\n', rng(), ctx) is None
    # Moving total into the loop would reset it on every iteration.
    # Moving it into the if would put the final return outside its scope.
    assert typed_mutations.mut_narrow_scope('\n\tlong total = 0;\n\twhile (thing)\n\t{\n\t\ttotal += 1;\n\t}\n\treturn 0;\n',
                                    rng(), ctx) is None
    assert typed_mutations.mut_narrow_scope('\n\tlong total = 0;\n\tif (thing)\n\t{\n\t\ttotal = 1;\n\t}\n\treturn total;\n',
                                    rng(), ctx) is None
    # the one-statement body of an if: a declaration cannot go before it
    assert typed_mutations.mut_name_test('\n\tif (thing)\n\t\tif (index > 0)\n\t\t\treturn 1;\n\treturn 0;\n', rng(),
                                 ctx) is None
    # a's address is taken, so only p can be volatile
    assert typed_mutations.mut_volatile_local('\n\tlong a = 0;\n\tlong *p = &a;\n', rng(), ctx) == \
        '\n\tlong a = 0;\n\tlong *volatile p = &a;\n'
    # Leave a local read only once to the inlining mutations.
    assert typed_mutations.mut_uncache_field('\n\tword flags = thing->flags;\n\treturn flags;\n', rng(), ctx) is None
    # one exit already; the last return is a local (mut_early_return's case); a void function
    assert typed_mutations.mut_single_exit('\n\treturn index + 2;\n', rng(), ctx) is None
    assert typed_mutations.mut_single_exit('\n\tlong r = 0;\n\tif (index)\n\t\treturn 1;\n\treturn r;\n', rng(), ctx) is None
    assert typed_mutations.mut_single_exit('\n\tif (index)\n\t\treturn 1;\n\treturn 2;\n', rng(),
                                   context.Context(PARAMS, 'void', HEADER)) is None
    # Replacing the final return with an assignment and a return would leave only
    # the assignment under the control of the unbraced while or if.
    assert typed_mutations.mut_single_exit('\n\tif (index)\n\t\treturn 1;\n\twhile (thing)\n\t\treturn thing->value;\n',
                                   rng(), ctx) is None
    assert typed_mutations.mut_single_exit('\n\tif (index)\n\t\treturn 1;\n\tif (thing)\n\t\treturn thing->value;\n',
                                   rng(), ctx) is None
    # The macro must be available and the field itself must be tested. Here the comparison tests a value.
    assert typed_mutations.mut_test_field_bit('\n\tif (thing->ready)\n\t\treturn 1;\n\treturn 0;\n', rng(),
                                      context.Context(PARAMS, 'long', '')) is None
    assert typed_mutations.mut_test_field_bit('\n\tif (thing->value > 2)\n\t\treturn 1;\n\treturn 0;\n', rng(), ctx) is None
    # the macro is undone only where it is tested, not where its bool is stored
    assert typed_mutations.mut_test_field_bit('\n\tlong n = TEST_FIELD_BIT(thing->count);\n\treturn n;\n', rng(), ctx) is None
    # Keep the alias if recomputing its address could reach a different object or another pointer could change it.
    # Also keep references bound to converted temporaries and aliases with a second declaration of the same name.
    assert typed_mutations.mut_remove_alias('\n\tlong *value = &thing->value;\n\tthing = g_thing;\n\treturn *value;\n', rng(), ctx) is None
    # a subscript on a pointer field is a memory load: a call or a store in the range blocks it
    assert typed_mutations.mut_remove_alias('\n\tlong *value = &thing->point[index].x;\n\tstore(1, true);\n\treturn *value;\n', rng(),
                                    ctx) is None
    assert typed_mutations.mut_remove_alias('\n\tlong *value = &thing->point[index].x;\n\tthing->point = g_thing->point;\n\treturn *value;\n',
                                    rng(), ctx) is None
    assert typed_mutations.mut_remove_alias('\n\tlong *value = &thing->point[index].x;\n\tindex++;\n\treturn *value;\n', rng(),
                                    ctx) is None
    assert typed_mutations.mut_remove_alias('\n\tlong *value = &thing->value;\n\tvalue++;\n\treturn *value;\n', rng(), ctx) is None
    assert typed_mutations.mut_remove_alias('\n\tlong *value = &index;\n\tlong **at = &value;\n\treturn *value;\n', rng(), ctx) is None
    assert typed_mutations.mut_remove_alias('\n\tlong *x = &thing->point->x;\n\tstore(1, true);\n\treturn *x;\n', rng(), ctx) is None
    assert typed_mutations.mut_remove_alias('\n\tlong const &value = thing->count;\n\treturn value;\n', rng(), ctx) is None
    assert typed_mutations.mut_remove_alias('\n\t{\n\t\tlong *v = &index;\n\t\tstore(*v, 1);\n\t}\n\tlong *v = &thing->value;\n'
                                    '\treturn *v;\n', rng(), ctx) is None


def test_removing_an_alias_preserves_the_address_it_captured():
    ctx = sample_context()
    remove_alias = typed_mutations.mut_remove_alias
    # The loop changes thing before the next iteration.
    loop = ('\n\tlong *value = &thing->value;\n\twhile (count--)\n\t{\n'
            '\t\tstore(*value, true);\n\t\tthing = g_thing;\n\t}\n\treturn 0;\n')
    assert remove_alias(loop, rng(), ctx) is None

    # The earlier pointer can go, but writing through it changes the index used to capture value.
    taken = '\n\tlong *at = &index;\n\tlong *value = &thing->point[index].x;\n\t*at = 0;\n\treturn *value;\n'
    variants = outputs(remove_alias, taken)
    assert variants and all('long *value' in out for out in variants)

    for index in ('index++', 'helper(index, 0)'):
        body = f'\n\tlong *value = &thing->point[{index}].x;\n\tstore(*value, true);\n\treturn *value;\n'
        assert remove_alias(body, rng(), ctx) is None
    unbraced = '\n\tif (index)\n\t\tlong *value = &thing->value;\n\treturn *value;\n'
    commented = '\n\tlong *value = &thing->value;\n\t// value: the count\n\treturn *value;\n'
    assert remove_alias(unbraced, rng(), ctx) is None
    assert remove_alias(commented, rng(), ctx) is None


def test_a_declaration_in_a_switch_gets_braces():
    body = '\n\tswitch (index)\n\t{\n\tcase 1:\n\t\tstore(thing->value, true);\n\t\tbreak;\n\t}\n\treturn 0;\n'
    out = typed_mutations.mut_hoist_argument(body, rng(), sample_context())
    assert out == ('\n\tswitch (index)\n\t{\n\tcase 1:\n\t{\n\t\tlong tmp0 = thing->value;\n\t\tstore(tmp0, true);\n'
                   '\t}\n\t\tbreak;\n\t}\n\treturn 0;\n')


def test_mutate_survives_bodies_the_typed_mutations_cannot_parse():
    body = '\n\twhile (x) {\n\t\ty = (z;\n\tif (q) {\n'  # unbalanced
    for seed in range(20):
        typed_mutations.mutate(body, random.Random(seed), mutations=typed_mutations.TYPED_MUTATIONS, context=sample_context())


@pytest.mark.sdk
def test_typed_mutation_results_compile(xdk_dir, tmp_path):
    """Use the SDK compiler's /Zs syntax check on every distinct input and expected output."""
    bodies = {variant for _, original, expected in CASES for variant in [original, *expected]}
    source = HEADER + ''.join(f'long f{k}({PARAMS})\n{{{b}}}\n\n' for k, b in enumerate(sorted(bodies)))
    path = tmp_path / 'typed.cpp'
    path.write_text(source)
    build.run_tool('CL.Exe', ['/Zs', '/TP', str(path)], str(tmp_path), xdk_dir)
