from matching.permute import context, helpers, typed_mutations
from permute_samples import HEADER, PARAMS, outputs, rng, sample_context


def test_helpers_preserve_evaluation_and_types():
    ctx = sample_context()
    # an argument the helper reads twice is evaluated once only when it is a name or a literal
    assert helpers.mut_inline_helper('\n\treturn doubled(index + 1);\n', rng(), ctx) is None
    # an argument the helper never reads is kept as a call unless it is a name or a literal
    assert helpers.mut_inline_helper('\n\treturn first(index, helper(index, count));\n', rng(), ctx) is None
    # a parameter type that cannot be written as a cast (a reference) leaves the call alone
    assert helpers.mut_inline_helper('\n\treturn by_ref(index);\n', rng(), ctx) is None
    # a helper from another file (an included header) stays a call: the file has helpers of its own, not this one
    assert helpers.mut_inline_helper('\n\treturn doubled(index);\n', rng(),
                                     context.Context(PARAMS, 'long', HEADER,
                                                     own='static inline long other(long a) { return a; }\n')) is None
    # an argument whose one read can be skipped (after '&&', '||' or in a '?:' arm) must be a name or literal
    assert helpers.mut_inline_helper('\n\treturn both(index, helper(index, count));\n', rng(), ctx) is None
    # two definitions of one name: the call might be the other overload
    assert helpers.mut_inline_helper('\n\treturn sq(index);\n', rng(), ctx) is None
    # a volatile local is read as often as the helper reads it
    assert helpers.mut_inline_helper('\n\tvolatile long v = index;\n\treturn doubled(v);\n', rng(), ctx) is None
    # a member function of the same name is not the helper
    assert helpers.mut_inline_helper('\n\treturn thing->doubled(index);\n', rng(), ctx) is None
    # the helper reads a global the function has a local of
    assert helpers.mut_inline_helper('\n\tlong g_scale = 2;\n\treturn scaled(index) + g_scale;\n', rng(), ctx) is None
    # a parameter named only in a comment is not read
    commented = context.Context(PARAMS, 'long', HEADER + 'static inline long pick(long a, long b) { return a /* b */; }\n')
    assert helpers.mut_inline_helper('\n\treturn pick(index, helper(index, count));\n', rng(), commented) is None


    # a helper stays out when the code is not its exact expression (operand order, precedence), or an
    # argument has a side effect or another type; for stores, when an argument is a field the stores could
    # change; expanding, when an argument read more than once is not a name, a literal or an address
    h = helpers.mut_existing_helper
    assert h('\n\tvector3f v;\n\treal d = v.k * v.k + v.j * v.j + v.i * v.i;\n\treturn (long)d;\n', rng(), ctx) is None
    assert h('\n\tvector3f v;\n\treturn (long)(2 * v.i * v.i + v.j * v.j + v.k * v.k);\n', rng(), ctx) is None
    assert h('\n\treturn ((s_entry *)g_pool->data)[helper(index, 0) & 0xffff].thing->value;\n', rng(), ctx) is None
    assert h('\n\tvector3f v;\n\tv.i = index * v.i;\n\tv.j = index * v.j;\n\tv.k = index * v.k;\n\treturn 0;\n', rng(),
             ctx) is None
    assert h('\n\tvector3f v;\n\treal *s = &v.i;\n\tv.i = *s * v.i;\n\tv.j = *s * v.j;\n\tv.k = *s * v.k;\n\treturn 0;\n',
             rng(), ctx) is None
    assert h('\n\tvector3f v;\n\tvector3f w;\n\tvector3f_scale(&v, (real)helper(index, 0), &w);\n\treturn 0;\n', rng(),
             ctx) is None
    # a one-expression helper in the file itself is mut_inline_helper's to expand; one in a header is this one's,
    # with the argument and result casts
    assert h('\n\tvector3f v;\n\treturn (long)dot3f(&v, &v);\n', rng(), ctx) is None
    assert h('\n\tvector3f v;\n\treturn (long)dot3f(&v, &v);\n', rng(), context.Context(PARAMS, 'long', HEADER, own='')) == \
        '\n\tvector3f v;\n\treturn (long)((real)(v.i * v.i + v.j * v.j + v.k * v.k));\n'
    # arguments named like the other parameters are substituted once, not again
    assert h('\n\tvector3f a;\n\tvector3f b;\n\treturn (long)dot3f(&b, &a);\n', rng(),
             context.Context(PARAMS, 'long', HEADER, own='')) == \
        '\n\tvector3f a;\n\tvector3f b;\n\treturn (long)((real)(b.i * a.i + b.j * a.j + b.k * a.k));\n'
    # a local named like a global the helper's code reads: the two would read different things
    listed = context.Context(PARAMS, 'long', HEADER + 'extern long *g_list;\nstatic inline long list_at(long i) { return g_list[i]; }\n')
    assert h('\n\treturn g_list[index];\n', rng(), listed) == '\n\treturn list_at(index);\n'
    assert h('\n\tlong g_list[4];\n\treturn g_list[index];\n', rng(), listed) is None
    assert h('\n\ts_pool *g_pool = 0;\n\treturn ENTRY_GET(index)->value;\n', rng(), ctx) is not None  # a macro reads it here too
    # #1064: an alias in a loop that writes its root after the use; a write through a pointer taken before it;
    # a side effect in its index; its declaration the unbraced body of an if; its name in a comment
    a = typed_mutations.mut_remove_alias
    assert a('\n\tlong *value = &thing->value;\n\twhile (count--)\n\t{\n\t\tstore(*value, true);\n\t\tthing = g_thing;\n\t}\n'
             '\treturn 0;\n', rng(), ctx) is None
    taken = '\n\tlong *at = &index;\n\tlong *value = &thing->point[index].x;\n\t*at = 0;\n\treturn *value;\n'
    assert all('long *value' in out for out in outputs(a, taken))  # 'at' may go ('index = 0;'), 'value' stays
    assert a('\n\tlong *value = &thing->point[index++].x;\n\tstore(*value, true);\n\treturn *value;\n', rng(), ctx) is None
    assert a('\n\tlong *value = &thing->point[helper(index, 0)].x;\n\tstore(*value, true);\n\treturn *value;\n', rng(),
             ctx) is None
    assert a('\n\tif (index)\n\t\tlong *value = &thing->value;\n\treturn *value;\n', rng(), ctx) is None
    assert a('\n\tlong *value = &thing->value;\n\t// value: the count\n\treturn *value;\n', rng(), ctx) is None
    # #1064: stores as the unbraced body of an if or a loop stay apart from the call, both ways
    assert h('\n\tvector3f v;\n\tvector3f w;\n\treal s = 2.0f;\n\tif (index)\n\t\tvector3f_scale(&v, s, &w);\n\treturn 0;\n',
             rng(), ctx) is None
    assert h('\n\tvector3f v;\n\tvector3f w;\n\treal s = 2.0f;\n\twhile (index--)\n\t\tvector3f_scale(&v, s, &w);\n'
             '\treturn 0;\n', rng(), ctx) is None
    assert h('\n\tvector3f v;\n\treal s = 2.0f;\n\tif (index)\n\t\tv.i = s * v.i;\n\tv.j = s * v.j;\n\tv.k = s * v.k;\n'
             '\treturn 0;\n', rng(), ctx) is None
    # #1064: a double literal is not a real argument (collapsing); expanding keeps the float conversion
    assert h('\n\tvector3f v;\n\tv.i = 0.3 * v.i;\n\tv.j = 0.3 * v.j;\n\tv.k = 0.3 * v.k;\n\treturn 0;\n', rng(), ctx) is None
    assert h('\n\tvector3f v;\n\tvector3f w;\n\tvector3f_scale(&v, 0.3, &w);\n\treturn 0;\n', rng(), ctx) == \
        '\n\tvector3f v;\n\tvector3f w;\n\tw.i = ((real)0.3) * v.i;\n\tw.j = ((real)0.3) * v.j;\n\tw.k = ((real)0.3) * v.k;\n\treturn 0;\n'
    # #1064: an argument with an operator has its real type: (x + y) with real x and y is not a long
    assert h('\n\treal x = 1.0f;\n\treal y = 2.0f;\n\treturn (x + y) > 0;\n', rng(), ctx) is None
    assert outputs(h, '\n\treturn (index + 1) > 0;\n') == {'\n\treturn is_positive((index + 1));\n',
                                                            '\n\treturn above((index + 1), 0);\n'}
    # #1064: a volatile local is read as often as the code reads it
    assert h('\n\tvolatile long v = index;\n\treturn v + v;\n', rng(), ctx) is None
    assert h('\n\tlong v = index;\n\treturn v + v;\n', rng(), ctx) == '\n\tlong v = index;\n\treturn doubled(v);\n'
    # #1064: a macro expands as the preprocessor does, no parentheses added; tokens stay apart
    assert h('\n\treturn TWICE_OF(index + 1);\n', rng(), ctx) == '\n\treturn index + 1 * 2;\n'
    assert h('\n\treturn -NEGATED(index);\n', rng(), ctx) == '\n\treturn - -index;\n'
    assert '\n\treturn - -index;\n' in outputs(h, '\n\treturn NEGATED(-index);\n')
    # #1064: code in a comment is not code
    assert h('\n\tvector3f v;\n\t// v.i * v.i + v.j * v.j + v.k * v.k\n\treturn 0;\n', rng(), ctx) is None
    # a helper the file defines after the function cannot be called from it
    late = context.Context(PARAMS, 'long', HEADER, start=HEADER.index('union vector3f'))
    assert h('\n\tvector3f v;\n\treal d = v.i * v.i + v.j * v.j + v.k * v.k;\n\treturn (long)d;\n', rng(), late) is None
