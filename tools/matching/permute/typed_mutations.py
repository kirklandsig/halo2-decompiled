"""Generate type-aware rewrites and select mutations for the search.

search.py calls mutate with the C++ text between a function's braces and a
random generator. The annealing search adds TYPED_MUTATIONS to the default
mutations and passes the function's Context from context.py. batch.py tries
each mutation separately to check that its results compile.

Each mutation returns a rewritten body or None. A rewrite can change what
the function does.
"""
import re

from reduced import match_brace

from .context import (ASSIGNMENTS, CAST, COMPARISONS, DECLARATION, INT_DECL, KEYWORDS, LVALUE,
                      MEMBER_CHAIN, POINTERS, TYPE, WIDTHS, WIDTH_NAMES, _address_taken, _arg_spans,
                      _block_kind, _block_lines, _brace_map, _controlled, _decl, _deref, _enclosing,
                      _in_literal, _indent, _indent_unit, _indented, _insert_before, _is_declaration,
                      _keyword_before, _line_start, _needs_braces, _normal, _opens_statement, _operators,
                      _outdented, _parens, _parenthesized, _reorderable, _scalar, _skip_space, _squash,
                      _statement_line, _unconst, _var_type, _zero_compared, declared_types, expr_type)
from .helpers import _postfix, _pure, mut_existing_helper, mut_inline_helper
from .mutations import (CHAR_TYPES, DECL, FIELD, INT_TYPES, MUTATIONS, TEMP_DECL, WEIGHTS, _fresh_temp,
                        _has_call, _if_head, _is_simple_statement, _literal_spans, _names, _split_top,
                        _starts_statement)


def mut_reorder_fields(body, rng, context=None):
    """Swap adjacent statements that share a name but pass _reorderable.
    For example, two stores through the same pointer can set different fields."""
    lines = body.split('\n')
    pairs = []
    for i in range(len(lines) - 1):
        a, b = lines[i], lines[i + 1]
        if not (_is_simple_statement(a) and _is_simple_statement(b)) or _indent(a) != _indent(b):
            continue
        if not (_names(a) & _names(b)) and not (_has_call(a) and _has_call(b)):
            continue  # mut_reorder already considers this pair
        if _reorderable(a, b) and not _controlled(body, _line_start(lines, i)):
            pairs.append(i)
    if not pairs:
        return None
    i = rng.choice(pairs)
    lines[i], lines[i + 1] = lines[i + 1], lines[i]
    return '\n'.join(lines)


def mut_move_statement(body, rng, context=None):
    """Move a simple statement at least two places in either direction.
    Every statement it passes must have the same indentation and pass
    _reorderable with the moving statement."""
    lines = body.split('\n')
    moves = []
    for i, line in enumerate(lines):
        if not _is_simple_statement(line):
            continue
        for step in (-1, 1):
            j = i + step
            while (0 <= j < len(lines) and _is_simple_statement(lines[j]) and _indent(lines[j]) == _indent(line)
                   and _reorderable(line, lines[j])):
                if abs(j - i) >= 2:
                    moves.append((i, j))
                j += step
    moves = [(i, j) for i, j in moves
             if not any(_controlled(body, _line_start(lines, k)) for k in range(min(i, j), max(i, j) + 1))]
    if not moves:
        return None
    i, j = rng.choice(moves)
    lines.insert(j, lines.pop(i))
    return '\n'.join(lines)


def _call_spans(text):
    """Return (open, close) indices for apparent calls with a name before the opening parenthesis."""
    out = []
    for m in re.finditer(r'([A-Za-z_]\w*)\s*\(', text):
        if m.group(1) in KEYWORDS:
            continue
        end = _split_top(text, m.end() - 1)
        if end is not None:
            out.append((m.end() - 1, end - 1))
    return out


TRIVIAL = re.compile(r'[A-Za-z_]\w*|-?\d[\w.]*|".*"|\'.*\'')


def mut_hoist_argument(body, rng, context=None):
    """Computes a call's argument into a new local just before the statement,
    so that it is evaluated before the call's other arguments."""
    lines = body.split('\n')
    types = declared_types(body, context)
    cands = []
    for i, line in enumerate(lines):
        if not _statement_line(line) or not _opens_statement(lines, i):
            continue
        for open_, close in _call_spans(line):
            for a, b in _arg_spans(line, open_ + 1, close):
                part = line[a:b]
                arg = part.strip()
                if not arg or TRIVIAL.fullmatch(arg) or '++' in arg or '--' in arg:
                    continue
                t = expr_type(arg, types, context)  # None for an assignment
                if t is not None and t != 'void':
                    s = a + len(part) - len(part.lstrip())
                    cands.append((i, s, s + len(arg), arg, t))
    if not cands:
        return None
    i, a, b, arg, t = rng.choice(cands)
    name = _fresh_temp(body)
    line = lines[i]
    lines[i] = line[:a] + name + line[b:]
    _insert_before(lines, i, [f'{_indent(line)}{_decl(t, name)} = {arg};'], _indent_unit(body))
    return '\n'.join(lines)


def _writes_name(line, name):
    """Look for assignments, increments, decrements or address-taking by name.
    This also matches members with that name. _writes_variable excludes them."""
    return re.search(r'\b%s\b\s*(?:(?:<<|>>|[-+*/%%&|^])?=(?!=)|\+\+|--)|(?:\+\+|--)\s*%s\b|(?<!&)&\s*%s\b'
                     % (name, name, name), line) is not None


def mut_inline_local(body, rng, context=None):
    """Inline the initializer of a local read once that mut_inline_temp skips.
    Cast it to the local's type if its inferred type is known and differs."""
    lines = body.split('\n')
    types = declared_types(body, context)
    cands = []
    for i, line in enumerate(lines):
        m = DECLARATION.match(line)
        if not m or not _is_declaration(m) or TEMP_DECL.match(line) or m.group('array') \
                or 'volatile' in m.group('type') + m.group('ptr'):
            continue
        e = re.fullmatch(r'\s*=\s*(?P<expr>[^;]+);\s*', line[m.end():])
        if not e:
            continue
        name, expr = m.group('name'), e.group('expr').strip()
        uses = [j for j, l in enumerate(lines) if j != i and re.search(r'\b%s\b' % name, l)]
        if len(uses) != 1 or uses[0] < i or len(re.findall(r'\b%s\b' % name, body)) != 2:
            continue
        j = uses[0]
        if _writes_name(lines[j], name) or lines[j].lstrip().startswith(('for', 'while', 'do')):
            continue
        if any(_names(expr) & _names(l) or _has_call(l) for l in lines[i + 1:j]):
            continue
        cands.append((i, j, name, expr, _var_type(m)))
    if not cands:
        return None
    i, j, name, expr, t = rng.choice(cands)
    value = _parens(expr)
    if expr_type(expr, types, context) not in (t, None):
        value = f'({t}){value}'
    lines[j] = re.sub(r'\b%s\b' % name, lambda _: value, lines[j])
    del lines[i]
    return '\n'.join(lines)


def _chain_reads(line):
    """The member chains (p->a.b) a line reads: (squashed text, start, end)."""
    out = []
    for m in MEMBER_CHAIN.finditer(line):
        before, after = line[:m.start()], line[m.end():]
        if re.search(r'(?:&|\+\+|--)\s*$', before) or re.match(r'\s*(?:(?:<<|>>|[-+*/%&|^])?=(?!=)|\+\+|--)', after):
            continue
        out.append((_squash(m.group('chain')), m.start(), m.end()))
    return out


def _writes_chain(line, key):
    """Whether a line writes the chain key (squashed), takes its address, or sets the chain's root."""
    root = re.match(r'[A-Za-z_]\w*', key).group(0)
    flat = _squash(line)
    k = re.escape(key)
    return (re.search(k + r'(?:(?:<<|>>|[-+*/%&|^])?=(?!=)|\+\+|--)', flat) is not None
            or re.search(r'(?:&|\+\+|--)' + k + r'(?![\w\[])', flat) is not None or _writes_name(line, root))


def mut_cache_field(body, rng, context=None):
    """Save a member chain such as p->field in a local before an eligible read.
    Replace reads until the block ends or _writes_chain detects a possible
    change to the field or the root variable."""
    lines = body.split('\n')
    types = declared_types(body, context)
    found = {}  # chain -> (first eligible line, inferred type)
    for i, line in enumerate(lines):
        s = line.strip()
        if s.startswith(('//', '#', 'else', '}', 'case', 'default')) or not s:
            continue
        d = DECLARATION.match(line)
        initializer = _squash(line[d.end():]).lstrip('=').rstrip(';') if d and _is_declaration(d) else None
        for key, _, _ in _chain_reads(line):
            if key not in found and key != initializer:  # a local already holds the whole expression
                found[key] = i, expr_type(key, types, context)
    # If _insert_before adds braces, only the statement on line i can use the new local.
    braced = {i: _needs_braces(lines, i) for i, _ in found.values()}
    cands = [k for k, (i, t) in found.items()
             if _scalar(t) and (not braced[i] or lines[i].rstrip().endswith(';')) and _opens_statement(lines, i)]
    if not cands:
        return None
    key = rng.choice(cands)
    i, t = found[key]
    field = re.findall(r'[A-Za-z_]\w*', key)[-1]
    used = set(re.findall(r'[A-Za-z_]\w*', body)) | set(types)
    name = field if field not in used and field not in KEYWORDS else _fresh_temp(body)
    depth = 0
    for j in range(i, len(lines)):
        if j > i and (braced[i] or _writes_chain(lines[j], key)):
            break
        line = lines[j]
        for k, a, b in reversed(_chain_reads(line)):
            if k == key:
                line = line[:a] + name + line[b:]
        lines[j] = line
        depth += line.count('{') - line.count('}')
        if depth < 0 or (j == i and _writes_chain(lines[j], key)):
            break
    _insert_before(lines, i, [f'{_indent(lines[i])}{_decl(t, name)} = {key};'], _indent_unit(body))
    return '\n'.join(lines)


def mut_uncache_field(body, rng, context=None):
    """Replace repeated reads of a local with the member chain that initialized it.
    mut_inline_temp and mut_inline_local handle locals read once."""
    lines = body.split('\n')
    types = declared_types(body, context)
    cands = []
    for i, line in enumerate(lines):
        m = DECLARATION.match(line)
        if not m or not _is_declaration(m) or m.group('array'):
            continue
        e = re.fullmatch(r'\s*=\s*(?P<expr>[^;]+?)\s*;\s*', line[m.end():])
        if not e or not MEMBER_CHAIN.fullmatch(e.group('expr')):
            continue
        name, expr = m.group('name'), e.group('expr')
        # Count the declaration and at least two uses.
        if len(re.findall(r'(?<![.>])\b%s\b' % name, body)) < 3 or any(_writes_name(l, name) for l in lines[i + 1:]):
            continue
        if expr_type(expr, types, context) not in (_var_type(m), None):
            continue
        cands.append((i, name, expr))
    if not cands:
        return None
    i, name, expr = rng.choice(cands)
    for j in range(i + 1, len(lines)):
        lines[j] = re.sub(r'(?<![.>])\b%s\b' % name, lambda _: expr, lines[j])
    del lines[i]
    return '\n'.join(lines)


def _boolean(expr):
    """Whether expr_type can infer bool without looking up any declarations."""
    return expr_type(expr, {}) == 'bool'


def _bool_operands(text, s, e, out):
    """Collects (start, end, kind) of the operands of a condition text[s:e]
    that are tested for truth: kind 'value' (x), 'not' (!x) or 'compare'
    (x == 0, x != 0)."""
    while s < e and text[s].isspace():
        s += 1
    while e > s and text[e - 1].isspace():
        e -= 1
    if s >= e:
        return
    part = text[s:e]
    ops = _operators(part)
    if _parenthesized(part):
        if _boolean(part[1:-1]):
            _bool_operands(text, s + 1, e - 1, out)
        else:
            out.append((s, e, 'value'))
        return
    for sep in ('||', '&&'):
        cuts = [k for k, op in ops if op == sep]
        if cuts:
            prev = s
            for k in cuts:
                _bool_operands(text, prev, s + k, out)
                prev = s + k + 2
            _bool_operands(text, prev, e, out)
            return
    kinds = {op for _, op in ops}
    if kinds & (ASSIGNMENTS | {'?', ':', ','}):
        return
    if part.startswith('!') and not ops:
        out.append((s, e, 'not'))
        rest = part[1:].strip()
        if _parenthesized(rest) and _boolean(rest[1:-1]):
            _bool_operands(text, s + part.index('(') + 1, e - 1, out)
    elif _zero_compared(part):
        out.append((s, e, 'compare'))
    elif not kinds & COMPARISONS:
        out.append((s, e, 'value'))


def _zero_test(part, kind):
    """The other spelling of a truth test: x <-> x != 0, !x <-> x == 0."""
    if kind == 'value':
        return f'{_parens(part)} != 0'
    if kind == 'not':
        return f'{part[1:].strip()} == 0'
    x, op = _zero_compared(part)
    return x if op == '!=' else f'!{_parens(x)}'


def mut_zero_compare(body, rng, context=None):
    """x <-> x != 0 and !x <-> x == 0 where a condition tests x for truth, and
    b = x <-> b = x != 0 when b is a bool (a local, a field, or the return value)."""
    types = declared_types(body, context)
    cands = []
    for m in re.finditer(r'\b(?:if|while)\s*\(', body):
        end = _split_top(body, m.end() - 1)
        if end is not None:
            found = []
            _bool_operands(body, m.end(), end - 1, found)
            cands.extend((s, e, _zero_test(body[s:e], kind)) for s, e, kind in found)
    bool_spans = [m.span('rhs') for m in re.finditer(
        r'(?m)^[ \t]*(?P<lhs>(?:bool\s+)?' + LVALUE
        + r')\s*=(?!=)\s*(?P<rhs>[^;]+?)\s*;', body)
        if m.group('lhs').startswith('bool') or expr_type(m.group('lhs'), types, context) == 'bool']
    if context is not None and context.returns == 'bool':
        bool_spans += [m.span('rhs') for m in re.finditer(r'\breturn\s+(?P<rhs>[^;]+?)\s*;', body)]
    for s, e in bool_spans:
        rhs = body[s:e]
        compared = _zero_compared(rhs)
        if compared and compared[1] == '!=':
            cands.append((s, e, compared[0]))
        elif not ({op for _, op in _operators(rhs)} & ({'&&', '||', '?', ':', ','} | COMPARISONS | ASSIGNMENTS)
                  or rhs in ('true', 'false') or rhs.startswith('!')):
            cands.append((s, e, f'{_parens(rhs)} != 0'))
    if not cands:
        return None
    s, e, new = rng.choice(cands)
    return body[:s] + new + body[e:]


def _reaches_return(body, i, name, pairs):
    """Can control reach 'return name;' from offset i without doing other work?
    Follow block exits, labels, gotos and breaks out of switches. Use the
    matching brace offsets in pairs to skip an if's untaken else branch."""
    for _ in range(64):  # bound the walk even if gotos form a cycle
        i = _skip_space(body, i)
        if i >= len(body):
            return False
        if body[i] == '}':
            o = pairs.get(i)
            kind = _block_kind(body, o) if o is not None else 'other'
            if kind not in ('if', 'else', 'block', 'switch'):
                return False
            i += 1
            if kind == 'if':
                j = _skip_space(body, i)
                # Include the character after 'else' so the word boundary can be checked.
                if re.match(r'else\b', body[j:j + 5]):
                    j = _skip_space(body, j + 4)
                    if j >= len(body) or body[j] != '{':
                        return False
                    i = pairs[j] + 1
            continue
        m = re.compile(r'goto\s+([A-Za-z_]\w*)\s*;').match(body, i)
        if m:
            label = re.search(r'(?:^|[;{}])\s*%s\s*:(?!:)' % m.group(1), body)
            if not label:
                return False
            i = label.end()
            continue
        m = re.compile(r'(?!default\b)[A-Za-z_]\w*\s*:(?!:)').match(body, i)
        if m:
            i = m.end()
            continue
        if re.compile(r'break\s*;').match(body, i):
            o = _enclosing(body, i, pairs)
            while o is not None and _block_kind(body, o) not in ('switch', 'while', 'for', 'do'):
                o = _enclosing(body, o, pairs)
            if o is None or _block_kind(body, o) != 'switch':
                return False
            i = pairs[o] + 1
            continue
        return re.compile(r'return\s+%s\s*;' % re.escape(name)).match(body, i) is not None
    return False


def mut_early_return(body, rng, context=None):
    """Try either rewrite in a function that ends with 'return r;' for a local r.

    Replace 'r = x;' with 'return x;' if control goes straight to a
    'return r;'. Drop a goto on the next line if present.

    Or replace an early 'return x;' in an if with 'r = x;' and put the
    remaining statements of the enclosing block in an else branch."""
    last = re.search(r'\breturn\s+([A-Za-z_]\w*)\s*;\s*$', body)
    declared = {m.group('name'): m.start() for m in DECLARATION.finditer(body) if _is_declaration(m)}
    if not last or last.group(1) not in declared:
        return None
    name = last.group(1)
    pairs = _brace_map(body)
    cands = []
    for m in re.finditer(r'(?m)^(?P<ind>[ \t]*)%s\s*=(?!=)\s*(?P<x>[^;]+);' % re.escape(name), body):
        if _reaches_return(body, m.end(), name, pairs):
            g = re.compile(r'[ \t]*\n[ \t]*goto\s+\w+\s*;').match(body, m.end())
            cands.append((m.start(), g.end() if g else m.end(), f'{m.group("ind")}return {m.group("x").strip()};'))
    for r in re.finditer(r'\breturn\s+(?P<x>[^;]+);', body):
        if r.start() < last.start():
            found = _single_exit(body, r, name, declared[name], last.start(), pairs, _indent_unit(body))
            if found is not None:
                cands.append(found)
    if not cands:
        return None
    s, e, new = rng.choice(cands)
    return body[:s] + new + body[e:]


def _single_exit(body, r, name, declared_at, last, pairs, unit):
    """Build the assignment and else branch for mut_early_return.

    r matches the early return. declared_at and last are the offsets of
    the result variable's declaration and the final return. pairs maps
    matching braces and unit is one level of indentation.
    Return (start, end, replacement) or None if the control flow rules fail."""
    o = _enclosing(body, r.start(), pairs)
    if o is not None and _block_kind(body, o) == 'if' and not body[r.end():pairs[o]].strip():
        then_end, (keyword, if_start) = pairs[o] + 1, _keyword_before(body, o)
    elif _controlled(body, r.start()):
        o, then_end, (keyword, if_start) = None, r.end(), _keyword_before(body, r.start())
    else:
        return None
    if keyword != 'if' or if_start < declared_at or re.search(r'\belse\s*$', body[:if_start]):
        return None
    k = _skip_space(body, then_end)
    if re.match(r'else\b', body[k:k + 5]):
        return None
    outer = _enclosing(body, if_start, pairs)
    if outer is not None and _block_kind(body, outer) not in ('if', 'else', 'block'):
        return None
    rest_end = pairs[outer] if outer is not None else last
    rest = _block_lines(body[then_end:rest_end])
    if any(re.match(r'\s*(?:case\b|default\s*:|[A-Za-z_]\w*\s*:(?!:))', l) for l in rest):
        return None
    if not _reaches_return(body, rest_end, name, pairs):
        return None
    line = body[body.rfind('\n', 0, if_start) + 1:if_start]
    ind = line if not line.strip() else _indent(line)
    assign = f'{name} = {r.group("x").strip()};'
    if o is not None:
        then = body[if_start:r.start()] + assign + body[r.end():then_end]
    else:
        then = body[if_start:r.start()].rstrip() + f'\n{ind}{{\n{ind}{unit}{assign}\n{ind}}}'
    if not rest:
        return if_start, then_end, then
    closing = body[body.rfind('\n', 0, rest_end) + 1:rest_end]
    return (if_start, rest_end, then + f'\n{ind}else\n{ind}{{\n' + '\n'.join(_indented(rest, unit)) + f'\n{ind}}}\n'
            + (closing if not closing.strip() else ''))


def mut_volatile_local(body, rng, context=None):
    """Toggle volatile on a local, as in 'volatile long x' or 's *volatile p'.
    mut_volatile_pointer qualifies the pointed-to type. mut_volatile_read
    qualifies a single access."""
    lines = body.split('\n')
    cands = []
    for i, line in enumerate(lines):
        m = DECLARATION.match(line)
        if not m or not _is_declaration(m) or m.group('array') or 'static' in m.group('type').split():
            continue
        if _address_taken(body, m.group('name')) or not _scalar(_var_type(m)):
            continue
        cands.append((i, m))
    if not cands:
        return None
    i, m = rng.choice(cands)
    line, kind, ptr, rest = lines[i], m.group('type'), m.group('ptr'), lines[i][m.end('ptr'):]
    if '*' in ptr:  # the qualifier after the last '*' is the local's own
        own = re.search(r'\*\s*volatile\b\s*$', ptr)
        ptr, rest = (ptr[:own.start()] + '*', rest.lstrip()) if own else (ptr.rstrip() + 'volatile ', rest.lstrip())
    elif re.search(r'\bvolatile\b', kind):
        kind = re.sub(r'\bvolatile\b\s*', '', kind)
    else:
        kind = 'volatile ' + kind
    lines[i] = line[:m.start('type')] + kind + ptr + rest
    return '\n'.join(lines)


def _neighbours(t):
    """Return types with opposite signedness or the next smaller or larger width.
    The one-byte integer types can also change to bool, and vice versa."""
    width, sign = WIDTHS[t]
    if sign == 'b':
        return ['char', 'byte']
    out = [WIDTH_NAMES[(width, 'u' if sign == 's' else 's')]]
    out += [WIDTH_NAMES[(w, sign)] for w in (width // 2, width * 2) if (w, sign) in WIDTH_NAMES]
    if width == 1:
        out.append('bool')
    return [n for n in out if n != t]


def mut_retype_wide(body, rng, context=None):
    """Changes a local's integer type to one of another width or signedness
    (short <-> word, char <-> short, byte <-> bool, ...), the changes
    mut_retype does not make."""
    lines = body.split('\n')
    cands = []
    for i, line in enumerate(lines):
        m = INT_DECL.match(line)
        if not m or _address_taken(body, re.match(r'\s*(\w+)', m.group('rest')).group(1)):
            continue  # a pointer to it would change type too
        old = DECL.match(line)
        family = (CHAR_TYPES if old.group('type') in CHAR_TYPES else INT_TYPES) if old else []
        choices = [t for t in _neighbours(m.group('type')) if t not in family]
        if choices:
            cands.append((i, m, choices))
    if not cands:
        return None
    i, m, choices = rng.choice(cands)
    lines[i] = m.group('indent') + m.group('pre') + rng.choice(choices) + m.group('rest')
    return '\n'.join(lines)


def mut_recast(body, rng, context=None):
    """Changes the integer type of a cast, (short)x or *(short *)p, to one of
    another width or signedness."""
    cands = list(CAST.finditer(body))
    if not cands:
        return None
    m = rng.choice(cands)
    t = rng.choice(_neighbours(m.group('type')))
    ptr = m.group('ptr')
    return body[:m.start()] + f'({t}{" " + ptr if ptr else ""})' + body[m.end():]


def mut_redundant_cast(body, rng, context=None):
    """Casts a variable where it is read to the type it already has, or takes
    away such a cast."""
    types = declared_types(body, context)
    cands = []
    for m in re.finditer(r'\((?P<type>' + TYPE + r')(?P<ptr>' + POINTERS + r')\)\s*(?P<name>[A-Za-z_]\w*)\b'
                         r'(?!\s*(?:\(|\[|\.|->))', body):
        if types.get(m.group('name')) == _var_type(m):
            cands.append((m.start(), m.end(), m.group('name')))
    lines = body.split('\n')
    offset = 0
    for line in lines:
        s = line.strip()
        if _statement_line(line) or re.match(r'(?:if|while)\s*\(', s):
            d = DECLARATION.match(line)
            skip = d.end('name') if d and _is_declaration(d) else 0
            for m in re.finditer(r'(?<![\w.>&])(?<!\+\+)(?<!--)(?<!::)\b(?P<name>[A-Za-z_]\w*)\b(?!\s*(?:\(|\[|\.|->|\+\+|--|'
                                 r'(?:<<|>>|[-+*/%&|^])?=(?!=)))', line):
                t = types.get(m.group('name'))
                if m.start() >= skip and _scalar(t) and not re.search(r'\)\s*$', line[:m.start()]):
                    cands.append((offset + m.start(), offset + m.end(), f'({t}){m.group("name")}'))
        offset += len(line) + 1
    if not cands:
        return None
    a, b, new = rng.choice(cands)
    return body[:a] + new + body[b:]


def mut_do_while(body, rng, context=None):
    """while (c) { b } <-> if (c) { do { b } while (c); }"""
    unit = _indent_unit(body)
    cands = []
    for m in re.finditer(r'(?m)^(?P<ind>[ \t]*)(?P<kw>while|if)\s*\(', body):
        close = _split_top(body, m.end() - 1)
        if close is None:
            continue
        k = _skip_space(body, close)
        if k >= len(body) or body[k] != '{':
            continue
        end = match_brace(body, k)
        ind, cond = m.group('ind'), body[m.end():close - 1].strip()
        if m.group('kw') == 'while':
            inner = _indented(_block_lines(body[k + 1:end]), unit)
            cands.append((m.start(), end + 1, f'{ind}if ({cond})\n{ind}{{\n{ind}{unit}do\n{ind}{unit}{{\n'
                          + '\n'.join(inner) + f'\n{ind}{unit}}} while ({cond});\n{ind}}}'))
            continue
        d = re.compile(r'\s*do\s*\{').match(body, k + 1)
        if not d:
            continue
        dend = match_brace(body, d.end() - 1)
        w = re.compile(r'\s*while\s*\((?P<c>.*)\)\s*;\s*$', re.S).match(body, dend + 1, end)
        j = _skip_space(body, end + 1)
        if w and _squash(w.group('c')) == _squash(cond) and not re.match(r'else\b', body[j:j + 5]):
            inner = _outdented(_block_lines(body[d.end():dend]), unit)
            cands.append((m.start(), end + 1, f'{ind}while ({cond})\n{ind}{{\n' + '\n'.join(inner) + f'\n{ind}}}'))
    if not cands:
        return None
    s, e, new = rng.choice(cands)
    return body[:s] + new + body[e:]


def mut_single_exit(body, rng, context=None):
    """Introduce a result local in a function with multiple value returns.

    If the final return expression is not already a local, declare one of
    the function's return type and end with 'result = x; return result;'.
    mut_early_return can then replace earlier returns with assignments."""
    returns = (context.returns if context else '').strip()
    if not returns or returns == 'void' or '&' in returns:
        return None
    exits = list(re.finditer(r'\breturn\s+(?P<x>[^;]+);', body))
    last = ([None] + list(re.finditer(r'(?m)^(?P<ind>[ \t]*)return\s+(?P<x>[^;]+);[ \t]*$', body)))[-1]
    # The last return found anywhere must also be the final statement on a line of its own.
    if len(exits) < 2 or not last or body[last.end():].strip() or exits[-1].start() != last.start() + len(last.group('ind')):
        return None
    declared = {m.group('name') for m in DECLARATION.finditer(body) if _is_declaration(m)}
    if last.group('x').strip() in declared or _controlled(body, last.start() + len(last.group('ind'))):
        return None  # An unbraced control statement would govern only the assignment.
    name, n = 'result', 0
    while re.search(r'\b%s\b' % name, body) or (context and re.search(r'\b%s\b' % name, context.params)):
        n += 1
        name = f'result{n}'
    unit = _indent_unit(body)
    decl = f'{returns}{name};' if returns.endswith('*') else f'{returns} {name};'
    ind = last.group('ind')
    tail = f'{ind}{name} = {last.group("x").strip()};\n{ind}return {name};'
    head = body[:last.start()] + tail + body[last.end():]
    return '\n' + unit + decl + head if head.startswith('\n') else unit + decl + '\n' + head


ALIAS_DECL = re.compile(r'^(?P<indent>[ \t]*)(?P<type>' + TYPE + r')(?P<ptr>' + POINTERS + r')\s*(?P<ref>&)?\s*'
                        r'(?P<name>[A-Za-z_]\w*)\s*=\s*(?P<amp>&)?\s*(?P<lv>' + LVALUE + r')\s*;\s*$')


def _writes_variable(line, name):
    """Whether a line assigns, increments, decrements or takes the address of the variable name (not a member so named)."""
    n = r'(?<![\w.>])%s\b' % re.escape(name)
    return re.search(n + r'\s*(?:(?:<<|>>|[-+*/%&|^])?=(?!=)|\+\+|--)|(?:\+\+|--)\s*' + n
                     + r'|(?<!&)&\s*' + n + r'(?!\s*(?:->|\.|\[))', line) is not None


def _writes_memory(line):
    """Look for a possible store through a pointer, array element or field.
    For increments and decrements the test examines the whole line."""
    flat = _squash(line)
    m = re.search(r'([^=;{}]*?)(?<![=!<>])(?:=(?!=)|\+=|-=|\*=|/=|%=|&=|\|=|\^=|<<=|>>=)', flat)
    if m and re.search(r'[*\[>.]', m.group(1)):
        return True
    return re.search(r'\+\+|--', flat) is not None and re.search(r'\*|->|\[', flat) is not None


def _lvalue_names(lv):
    """The variable names an lvalue reads (its root and the names in its indices), not its members."""
    return set(re.findall(r'(?<![\w.>])[A-Za-z_]\w*', lv)) - KEYWORDS


def _lvalue_pointers(lv):
    """Return lvalue prefixes used to check for changes to an address.
    For a->b->c the prefix is a->b. For an indexed field such as a->b[i]
    or a.b[i] the prefix ends before the field access, giving a."""
    flat = _squash(lv)
    out = [flat[:m.start()] for m in re.finditer(r'->', flat)
           if re.search(r'(?:->|\.|\])[A-Za-z_]\w*$|\]$', flat[:m.start()])]
    out += [flat[:m.start()] for m in re.finditer(r'(?:->|\.)\s*[A-Za-z_]\w*\s*\[', flat)]
    return out


def _reads_memory(lv, types):
    """Whether the address an lvalue names depends on memory a call could change: a pointer loaded
    from a field or an element (a->b->c, a[i]->c), a global it indexes or goes through (g->x, g[i]),
    or an index that reads memory or a global (a[*p], a[b->n], a[g])."""
    flat = _squash(lv)
    if _lvalue_pointers(lv):
        return True
    root = re.match(r'[A-Za-z_]\w*', flat).group(0)
    rest = flat[len(root):]
    if root not in types and re.match(r'(?:->|\[)', rest):
        return True
    for index in re.findall(r'\[([^\[\]]*)\]', flat):
        if re.search(r'\*|->|\.|\[', index) or any(n not in types for n in _lvalue_names(index)):
            return True
    return False


def _line_offsets(lines):
    """Return the character offset of each line in the body split on newline."""
    offsets = [0]
    for line in lines[:-1]:
        offsets.append(offsets[-1] + len(line) + 1)
    return offsets


def _scope_end(body, pos, pairs):
    """The end of the block a declaration at pos lives in (its '}', or the body's end)."""
    o = _enclosing(body, pos, pairs)
    return pairs[o] if o is not None else len(body)


def _stable_alias(lines, i, span, name, lv, amp, types):
    """Check whether name can keep referring to the same lvalue lv.

    Line i declares the alias. span runs from the next line to the end of
    its scope. amp is the '&' in a pointer initializer, or None for a
    reference. Check the rest of the body too for addresses that escape."""
    if amp and any(re.search(r'(?<!&)&\s*%s\b' % name, l) for l in span):
        return False                                            # the pointer's address (a reference's is lv's)
    if amp and any(_writes_variable(re.sub(r'\*\s*%s\b' % name, '', l), name) for l in span):
        return False                                            # the pointer itself moves
    if any(_writes_variable(l, n) for n in _lvalue_names(lv) for l in span):
        return False
    others = '\n'.join(lines[:i] + lines[i + 1:])
    if any(re.search(r'(?<!&)&\s*%s\b(?!\s*(?:->|\.|\[))' % re.escape(n), others) for n in _lvalue_names(lv)):
        return False                                            # a pointer to it could write it unseen
    if any(_writes_chain(l, p) for p in _lvalue_pointers(lv) for l in span):
        return False
    if _reads_memory(lv, types) and any(_has_call(l) or _writes_memory(l) for l in span):
        return False
    return True


def mut_remove_alias(body, rng, context=None):
    """Replace a local reference with its initializer or a pointer with the
    address it holds. Check the types and look for changes to that address
    within the declaration's scope."""
    lines = body.split('\n')
    types = declared_types(body, context)
    pairs = _brace_map(body)
    spans = _literal_spans(body)
    starts = _line_offsets(lines)
    cands = []
    for i, line in enumerate(lines):
        m = ALIAS_DECL.match(line)
        if not m or m.group('type').split()[0] in KEYWORDS or 'volatile' in m.group('type') + m.group('ptr'):
            continue
        ref, amp = m.group('ref'), m.group('amp')
        # Accept either 'T &name = lv' or 'T *name = &lv'.
        if bool(ref) == bool(amp) or (amp and '*' not in m.group('ptr')):
            continue
        name, lv = m.group('name'), m.group('lv').strip()
        if name in _lvalue_names(lv) or (context and re.search(r'\b%s\b' % name, context.params)) or not _pure(lv):
            continue
        declared = _normal(m.group('type'), m.group('ptr').count('*'))
        target = declared if ref else _deref(declared)
        got = expr_type(lv, types, context)
        if not target or got is None or _unconst(got) != _unconst(target):
            continue
        at = starts[i] + len(m.group('indent'))
        if _controlled(body, at):
            continue                                            # deleting it would hand the if its next statement
        if sum(1 for l in lines if (d := DECLARATION.match(l)) and _is_declaration(d) and d.group('name') == name) > 1:
            continue
        word = r'(?<![\w.])(?<!->)%s\b' % re.escape(name)
        if any(_in_literal(spans, x.start()) for x in re.finditer(word, body)):
            continue                                            # in a comment or a string
        uses = [j for j, l in enumerate(lines) if j != i and re.search(word, l)]
        if not uses or uses[0] < i:
            continue
        end = _scope_end(body, at, pairs)
        last = max(j for j in range(len(lines)) if starts[j] <= end)
        span = lines[i + 1:last + 1]
        if not _stable_alias(lines, i, span, name, lv, amp, types):
            continue
        cands.append((i, uses, name, lv, bool(amp)))
    if not cands:
        return None
    i, uses, name, lv, pointer = rng.choice(cands)

    return _replace_alias(lines, i, uses, name, lv, pointer)


def _replace_alias(lines, i, uses, name, lv, pointer):
    """Rewrite name on the line numbers in uses, delete declaration i and
    return the joined body. For a pointer, '*name' becomes lv, 'name->'
    becomes 'lv.' and a bare name becomes the address of lv."""
    def use(x):
        star, arrow = x.group('star'), x.group('arrow')
        nxt = x.string[x.end():x.end() + 1]
        if pointer and arrow:
            return (star or '') + lv + '.'
        if pointer and star and nxt not in '[(':
            return lv
        if pointer:
            pre = x.string[:x.start()].rstrip()
            post = x.string[x.end():].lstrip()
            bare = '&' + lv if pre.endswith(('(', ',', '=', 'return')) and post[:1] in (')', ',', ';') else f'(&{lv})'
            return (star or '') + bare
        return (star or '') + lv + (arrow or '')

    def untight(x):
        # Remove grouping parentheses left by substitution, as in (*r)->x.
        # Keep parentheses that may belong to a call, condition, sizeof or cast.
        pre, post = x.string[:x.start()].rstrip(), x.string[x.end():].lstrip()
        own = not re.search(r'[\w)\]]$', pre) and (post[:1] in (')', ',', ';', ']') or post.startswith(('->', '.', '[')))
        return x.group(1) if own else x.group(0)

    pat = re.compile(r'(?P<star>\*\s*)?(?<![\w.])(?<!->)%s\b(?P<arrow>\s*->)?' % re.escape(name))
    tight = re.compile(r'\(\s*(%s)\s*\)' % re.escape(lv)) if _postfix(lv) else None
    for j in uses:
        lines[j] = pat.sub(use, lines[j])
        if tight:
            lines[j] = tight.sub(untight, lines[j])             # (*r) -> (x) -> x
    del lines[i]
    return '\n'.join(lines)


TESTED_FIELD = re.compile(r'(?:(?<=if \()|(?<=while \()|(?<=!)|(?<=&& )|(?<=\|\| ))(?P<f>' + FIELD
                          + r')(?=\s*(?:\)|&&|\|\|))')


def mut_test_field_bit(body, rng, context=None):
    """Wrap or unwrap a field, array element or global tested for truth.
    TEST_FIELD_BIT casts its argument to bool in base_definitions.h.
    Try this only if the source or its included headers mention the macro."""
    if not context or 'TEST_FIELD_BIT' not in context.text:
        return None
    cands = []
    for m in re.finditer(r'TEST_FIELD_BIT\(\s*(?P<f>' + FIELD + r')\s*\)', body):
        if body[:m.start()].endswith(('if (', 'while (', '!', '&& ', '|| ')) \
                and re.match(r'\s*(?:\)|&&|\|\|)', body[m.end():]):  # same condition boundaries as TESTED_FIELD
            cands.append((m.start(), m.end(), m.group('f')))
    for m in TESTED_FIELD.finditer(body):
        # 'TEST_FIELD_BIT(' is 15 characters long.
        if body[max(0, m.start() - 15):m.start()].endswith('TEST_FIELD_BIT('):
            continue
        cands.append((m.start(), m.end(), f'TEST_FIELD_BIT({m.group("f")})'))
    if not cands:
        return None
    s, e, new = rng.choice(cands)
    return body[:s] + new + body[e:]


NAMED_TEST = re.compile(r'^(?P<indent>[ \t]*)bool\s+(?P<name>test\d+)\s*=\s*(?P<cond>.+);\s*$')


def mut_name_test(body, rng, context=None):
    """Store an if condition containing &&, ||, ==, !=, < or > in a local bool.
    The test also matches member access with -> and shift operators.
    The reverse rewrite inlines a test0-style local used only by the next if.
    steer_lint.py classifies a new flag local as 'match only'."""
    lines = body.split('\n')
    cands = []
    for i, line in enumerate(lines):
        h = _if_head(line)
        if (h and h[2].strip() in ('', '{') and re.search(r'&&|\|\||[<>!=]=|[<>]', h[1])
                and _starts_statement(lines, i, labels=False)):
            cands.append(('name', i))
        m = NAMED_TEST.match(line)
        if m and i + 1 < len(lines) and len(re.findall(r'\b%s\b' % m.group('name'), body)) == 2:
            h = _if_head(lines[i + 1])
            if h and h[1].strip() == m.group('name'):
                cands.append(('inline', i))
    if not cands:
        return None
    kind, i = rng.choice(cands)
    if kind == 'name':
        indent, cond, rest = _if_head(lines[i])
        n = 0
        while re.search(r'\btest%d\b' % n, body):
            n += 1
        lines[i:i + 1] = [f'{indent}bool test{n} = {cond.strip()};', f'{indent}if (test{n}){rest}']
    else:
        m = NAMED_TEST.match(lines[i])
        rest = _if_head(lines[i + 1])[2]
        lines[i:i + 2] = [f'{m.group("indent")}if ({m.group("cond").strip()}){rest}']
    return '\n'.join(lines)


NARROW_DECL = re.compile(r'^(?P<indent>[ \t]*)(?:const\s+)?(?:unsigned\s+|signed\s+)?[A-Za-z_]\w*[ \t]*\**[ \t]*'
                         r'(?P<name>[A-Za-z_]\w*)\s*(?:=\s*(?P<value>[-+]?(?:0x[0-9a-fA-F]+|\d+(?:\.\d*)?f?|true|false'
                         r'|NONE|NULL))\s*)?;\s*$')


def mut_narrow_scope(body, rng, context=None):
    """Move a local with a constant initializer or none into the innermost
    block containing all its uses. Put its declaration first in that block.
    Skip moves into or across switches, loops and unrecognized blocks.
    A loop could repeat the initialization on every iteration."""
    lines = body.split('\n')
    starts = _line_offsets(lines)
    pairs = _brace_map(body)
    cands = []
    for i, line in enumerate(lines):
        m = NARROW_DECL.match(line)
        if not m or line.split()[0] in KEYWORDS or not _starts_statement(lines, i, labels=False):
            continue
        name = m.group('name')
        if any(x.start() < starts[i] for x in re.finditer(r'\b%s\b' % name, body)):
            continue  # the name is used above: another scope's local, or a parameter
        outer = _enclosing(body, starts[i], pairs)
        uses = [x.start() for x in re.finditer(r'\b%s\b' % name, body) if x.start() > starts[i] + len(line)]
        if not uses or (outer is not None and uses[-1] > pairs[outer]):
            continue
        block = _enclosing(body, uses[0], pairs)
        while block is not None and block != outer and not all(block < u < pairs[block] for u in uses):
            block = _enclosing(body, block, pairs)
        if block is None or block == outer or not block > starts[i]:
            continue
        chain, ok = block, True
        while chain is not None and chain != outer:
            if _block_kind(body, chain) in ('for', 'while', 'do', 'switch', 'other'):
                ok = False
            chain = _enclosing(body, chain, pairs)
        if ok:
            cands.append((i, block))
    if not cands:
        return None
    i, block = rng.choice(cands)
    declaration = lines[i].strip()
    opening = body.count('\n', 0, block)
    after = block + 1 - starts[opening]
    line = lines[opening]
    if line[after:].strip():
        lines[opening] = line[:after] + ' ' + declaration + ' ' + line[after:].lstrip()
    else:
        first = lines[opening + 1]
        inner = _indent(first) if first.strip() else _indent(line) + _indent_unit(body)
        lines.insert(opening + 1, inner + declaration)
    del lines[i]
    return '\n'.join(lines)


TYPED_MUTATIONS = [mut_reorder_fields, mut_move_statement, mut_hoist_argument, mut_inline_local, mut_cache_field,
                   mut_uncache_field, mut_zero_compare, mut_early_return, mut_volatile_local, mut_retype_wide, mut_recast,
                   mut_redundant_cast, mut_do_while, mut_single_exit, mut_inline_helper, mut_test_field_bit,
                   mut_remove_alias, mut_existing_helper, mut_name_test, mut_narrow_scope]
PARSE_ERRORS = (ValueError, IndexError)  # errors mutate treats as a failed typed rewrite


def mutate(body, rng, count=None, mutations=None, context=None):
    """Try count rounds of rewriting. If count is zero or None, choose one
    round twice as often as two. Each round draws from mutations (default MUTATIONS) by
    WEIGHTS, without replacement, until a rewrite changes the body.

    Only TYPED_MUTATIONS receive context. If one raises a PARSE_ERRORS
    exception, try the next mutation. Return the resulting body, or None
    if no round changed it."""
    count = count or rng.choice([1, 1, 2])
    mutations = MUTATIONS if mutations is None else mutations
    changed = False
    for _ in range(count):
        order = mutations[:]
        while order:
            mut = rng.choices(order, [WEIGHTS.get(m, 1) for m in order])[0]
            order.remove(mut)
            if mut in TYPED_MUTATIONS:
                try:
                    new = mut(body, rng, context)
                except PARSE_ERRORS:
                    new = None
            else:
                new = mut(body, rng)
            if new is not None and new != body:
                body, changed = new, True
                break
    return body if changed else None
