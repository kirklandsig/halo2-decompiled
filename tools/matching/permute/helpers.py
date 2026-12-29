"""Replace C++ expressions and stores with helper calls, or expand calls in place.

typed_mutations.mutate calls mut_inline_helper and mut_existing_helper with
a function body, a random generator and a Context containing the source and
its headers. Each returns a body with one randomly chosen change, or None
if no change applies.
"""
import re
from collections import Counter
from dataclasses import dataclass
from functools import cached_property

from reduced import match_brace

from .context import (ASSIGNMENTS, COMPARISONS, KEYWORDS, POINTERS, TYPE, VARIABLE, WIDTHS, _controlled,
                      _in_literal, _normal, _operators, _parenthesized, _squash, _unconst,
                      declared_types, expr_type)
from .mutations import CALLEE, NOT_NAMES, _call_args, _literal_spans, _split_top

STATIC_HELPER = re.compile(r'^[ \t]*(?:static|PRIVATE)[ \t]+(?:(?:__forceinline|inline)[ \t]+)?(?P<ret>(?:const[ \t]+)?[A-Za-z_]\w*'
                           r'(?:[ \t]*\*)*)[ \t]*\b(?P<name>[A-Za-z_]\w*)[ \t]*\((?P<params>[^()]*)\)\s*\{\s*'
                           r'return\s+(?P<expr>[^;{}]+);\s*\}', re.M)
SIMPLE_ARG = re.compile(r'^\s*(?:[A-Za-z_]\w*|-?\d[\w.]*)\s*$')


def _helper_params(params):
    """Parse a helper's parameter list into (type, name) pairs.

    An empty list or 'void' gives []. Return None for an unrecognized name,
    a reference, an array, a function pointer, a default argument or '...'.
    """
    out = []
    for p in [p.strip() for p in params.split(',')] if params.strip() not in ('', 'void') else []:
        m = re.search(r'([A-Za-z_]\w*)\s*$', p)
        if not m or m.group(1) in NOT_NAMES or p == m.group(1) or re.search(r'[&\[\]()=]|\.\.\.', p):
            return None
        out.append((p[:m.start()].strip(), m.group(1)))
    return out


def _param_name(name):
    """Return a regex that matches name as a whole word except immediately
    after '.' or '->'. In 'a>b', b still matches."""
    return r'(?<![\w.])(?<!->)%s\b' % re.escape(name)


def _volatile_names(body, context):
    """The locals and parameters declared volatile."""
    found = set()
    for text in (context.params if context else '', body):
        for m in VARIABLE.finditer(text):
            if 'volatile' in m.group('type') + m.group('ptr'):
                found.add(m.group('name'))
    return found


def _plain_arg(a, volatile, context):
    """Whether a is a numeric literal or a name we allow expansion to repeat or omit.

    Exclude names in the supplied volatile set and macros defined in the
    source or its headers. Even an object-like macro can expand to a call.
    """
    if not SIMPLE_ARG.match(a):
        return False
    a = a.strip()
    if a in volatile:
        return False
    return not (context and re.search(r'^[ \t]*#[ \t]*define[ \t]+%s\b' % re.escape(a), context.text, re.M))


def _declared_more_than_once(name, text):
    """Whether text contains more than one declaration of name.

    Count both prototypes and definitions because we cannot resolve overloads.
    """
    n = 0
    for m in re.finditer(r'^[ \t]*(?:[A-Za-z_][\w:]*[ \t*&]+)+\**[ \t]*%s[ \t]*\(' % re.escape(name), text, re.M):
        words = re.findall(r'[A-Za-z_]\w*', m.group(0))
        if len(words) >= 2 and words[-2] not in KEYWORDS:
            n += 1
    return n > 1


def _local_helpers(own, body, context):
    """Map each helper eligible for inlining in body to (return type, parameters, expression).

    Search the source file alone (own), but check for other declarations
    in the headers too. Skip expressions with comments or names that the
    caller's locals or parameters would hide.
    """
    helpers = {}
    types = declared_types(body, context)
    for m in STATIC_HELPER.finditer(own):
        params = _helper_params(m.group('params'))
        expr = m.group('expr').strip()
        if params is None or '//' in expr or '/*' in expr or _declared_more_than_once(m.group('name'), context.text):
            continue
        names = {n for _, n in params}
        free = set(re.findall(r'(?<![\w.])(?<!->)[A-Za-z_]\w*', expr)) - names - KEYWORDS
        if free & set(types):
            continue                                            # it would read the caller's local of that name
        helpers[m.group('name')] = (m.group('ret').strip(), params, expr)
    return helpers


def mut_inline_helper(body, rng, context=None):
    """Replace one call to a static or PRIVATE helper in the same source file
    with its single return expression.

    Cast each argument to its parameter type and the result to the return
    type to preserve conversions such as narrowing or rounding to float.

    If a parameter occurs zero times or more than once, its argument must
    pass _plain_arg. Require this of every argument when the expression
    contains '?', '&&' or '||', which can skip an evaluation.
    """
    own = getattr(context, 'own', None) if context else None
    if not own:
        return None
    helpers = _local_helpers(own, body, context)
    if not helpers:
        return None
    volatile = _volatile_names(body, context)
    literals = _literal_spans(body)
    cands = []
    for m in re.finditer(r'(?<![\w.])(?<!->)(?P<name>' + '|'.join(map(re.escape, helpers)) + r')\s*\(', body):
        if _in_literal(literals, m.start()):
            continue
        ret, params, expr = helpers[m.group('name')]
        got = _call_args(body, m.end() - 1)
        if got is None:
            continue
        spans, end = got
        args = [body[s:e].strip() for s, e in spans]
        if args == [''] and not params:
            args = []
        if len(args) != len(params):
            continue
        conditional = re.search(r'\?|&&|\|\|', expr) is not None
        if any((conditional or len(re.findall(_param_name(p), expr)) != 1) and not _plain_arg(a, volatile, context)
               for (_, p), a in zip(params, args)):
            continue
        # substitute every parameter at once, so an argument naming another parameter stays put
        lookup = {p: f'(({ty}){a})' if _plain_arg(a, volatile, context) else f'(({ty})({a}))'
                  for (ty, p), a in zip(params, args)}
        new = expr
        if params:
            new = re.sub('|'.join(_param_name(p) for _, p in params), lambda x: lookup[x.group(0)], expr)
        cands.append((m.start(), end, f'(({ret})({new}))'))
    if not cands:
        return None
    s, e, new = rng.choice(cands)
    return body[:s] + new + body[e:]


HELPER_DEF = re.compile(r'^[ \t]*(?P<pre>(?:(?:static|PRIVATE|inline|__inline|__forceinline)[ \t]+)+)'
                        r'(?P<ret>(?:const[ \t]+)?[A-Za-z_]\w*(?:[ \t]*\*)*)[ \t]*\b(?P<name>[A-Za-z_]\w*)[ \t]*'
                        r'\((?P<params>[^()]*)\)\s*\{', re.M)
MACRO_DEF = re.compile(r'^[ \t]*#[ \t]*define[ \t]+(?P<name>[A-Za-z_]\w*)\((?P<params>[\w \t,]*)\)[ \t]+(?P<body>[^\n]+?)[ \t]*$',
                       re.M)
HELPER_STORE = re.compile(r'(?P<lhs>[A-Za-z_]\w*\s*->\s*[A-Za-z_]\w*(?:\s*(?:\.|->)\s*[A-Za-z_]\w*)*)\s*=(?!=)\s*(?P<rhs>[^;]+)')
CAPTURE = (r'(?:\(\s*[A-Za-z_][\w \t]*\**\s*\)\s*)?(?:[A-Za-z_]\w*(?:\s*(?:\.|->)\s*[A-Za-z_]\w*|\s*\[[^\[\]\n]*\])*'
           r'|-?\d[\w.]*|\([^()\n]*\))')
SIMPLE_CAPTURE = r'(?:[A-Za-z_]\w*|-?\d[\w.]*)'


@dataclass
class _Helper:
    kind: str          # 'expr' (return e;), 'stmts' (stores through pointer parameters) or 'macro'
    name: str
    ret: str
    params: list       # (type or None, name)
    parts: list        # the expression, or the statements without their ';'
    own: bool          # defined in the function's own file
    usable: bool       # may introduce a call here (header, earlier definition or unknown function position)

    @cached_property
    def words(self):
        """Names to look for in the caller before trying to match this helper.

        Exclude parameters, keywords and words immediately after '.' or '>'.
        """
        params = {n for _, n in self.params}
        return {w for w in re.findall(r'(?<![\w.>])[A-Za-z_]\w*', ' '.join(self.parts))
                if w not in params and w not in KEYWORDS}


def _number_type(e):
    """Infer a numeric literal's type, or return None for an unrecognized form.

    Treat 0.5f as real and 0.5 as double. Treat integers with a U suffix
    or a value above 0x7fffffff (the largest signed 32-bit long) as dword.
    Other integers give long.
    """
    m = re.fullmatch(r'(?:\d+\.\d*|\.\d+|\d+(?=[eE]))(?:[eE][-+]?\d+)?(?P<f>[fF])?|(?P<i>0[xX][0-9a-fA-F]+|\d+)'
                     r'(?P<s>[uUlL]*)', e)
    if not m:
        return None
    if m.group('i') is None:
        return 'real' if m.group('f') else 'double'
    if 'u' in m.group('s').lower() or int(m.group('i'), 0 if m.group('i').lower().startswith('0x') else 10) > 0x7fffffff:
        return 'dword'
    return 'long'


def _arith_type(expr, types, context):
    """Estimate the type of expr from local declarations (types) and context.

    Comparisons and logical operators give bool. For arithmetic, double
    takes precedence over real, then dword over long. Narrow integers
    promote to long. If a top-level operator is a shift, use only the
    first operand's type after checking all operand types.
    Return None when the type cannot be inferred.
    """
    e = expr.strip()
    if not e:
        return None
    ops = _operators(e)
    if not ops:
        if _parenthesized(e):
            return _arith_type(e[1:-1], types, context)
        if e[0] == '!':
            return 'bool'
        if e[0] in '-+~' and not e.startswith(('--', '++')):
            t = _arith_type(e[1:], types, context)
            return 'long' if t in ('short', 'word', 'char', 'byte', 'bool', 'int') else t
        lit = _number_type(e)
        if lit:
            return lit
        t = expr_type(e, types, context)
        return 'long' if t == 'int' else t
    names = {op for _, op in ops}
    if names & (ASSIGNMENTS | {',', '?', ':'}):
        return None
    if names & ({'&&', '||'} | COMPARISONS):
        return 'bool'
    leaves, s = [], 0
    for k, op in ops:
        leaves.append(e[s:k])
        s = k + len(op)
    leaves.append(e[s:])
    operand_types = [_arith_type(leaf, types, context) for leaf in leaves]
    if None in operand_types or any(t.endswith('*') for t in operand_types):
        return None
    if names & {'<<', '>>'}:
        operand_types = operand_types[:1]
    if any(t in ('real', 'float', 'double') for t in operand_types):
        return 'double' if 'double' in operand_types else 'real'
    if any(_unconst(t) in ('dword', 'unsigned long', 'unsigned int', 'unsigned') for t in operand_types):
        return 'dword'
    return 'long' if all(t in WIDTHS or t == 'int' for t in operand_types) else None


def _same_type(a, b):
    """Compare known types ignoring const and treating long and int as equivalent."""
    a, b = _unconst(a), _unconst(b)
    return a is not None and a != '' and (a == b or {a, b} <= {'long', 'int'})


def _macros(text, own_end, start):
    """Collect single-line function-like macros with expression bodies.

    own_end separates the source file from its headers in text. start is
    the position of the function body in that file, or None if unknown.
    """
    out = []
    for m in MACRO_DEF.finditer(text):
        body, names = m.group('body').strip(), [p.strip() for p in m.group('params').split(',') if p.strip()]
        if any(c in body for c in '#;{}\\') or body.startswith('//') or not names or len(set(names)) != len(names):
            continue
        if any(re.search(r'(?:\.|->)\s*%s\b' % re.escape(p), body) for p in names) or '//' in body or '/*' in body:
            continue
        own = m.start() < own_end
        usable = not own or start is None or m.start() < start
        out.append(_Helper('macro', m.group('name'), '', [(None, p) for p in names], [body], own, usable))
    return out


def _helpers(context):
    """Collect and cache helpers and macros from the source file and its headers.

    Keep later definitions too. The usable flag controls whether a rewrite
    may introduce a call. Expanding an existing call does not require it.
    """
    if not context or not context.text:
        return []
    if 'helpers' in context._cache:
        return context._cache['helpers']
    text, own_end = context.text, len(context.own) if context.own and context.text.startswith(context.own) else 0
    start = getattr(context, 'start', None)
    out = []
    for m in HELPER_DEF.finditer(text):
        params = _helper_params(m.group('params'))
        if params is None:
            continue
        try:
            close = match_brace(text, m.end() - 1)
        except ValueError:
            continue
        inner = text[m.end():close].strip()
        own = m.start() < own_end
        if own and start is not None and m.start() < start < close:
            continue                                        # the function itself
        usable = not own or start is None or close < start
        ret = m.group('ret').strip()
        r = re.fullmatch(r'return\s+(?P<e>[^;{}]+);', inner)
        if r and ret != 'void':
            out.append(_Helper('expr', m.group('name'), ret, params, [r.group('e').strip()], own, usable))
            continue
        stmts = [s.strip() for s in inner.split(';')]
        if stmts[-1] != '' or len(stmts) < 2:
            continue
        stmts = stmts[:-1]
        pointers = {n for t, n in params if t.endswith('*')}
        last = re.fullmatch(r'return\s+(?P<p>[A-Za-z_]\w*)', stmts[-1])
        # A store helper may return a pointer parameter. A standalone call discards that result.
        if last and last.group('p') in pointers and ret != 'void':
            stmts = stmts[:-1]
        elif ret != 'void':
            continue
        if stmts and all((store := HELPER_STORE.fullmatch(s))
                         and re.match(r'\s*(\w+)', store.group('lhs')).group(1) in pointers
                         and '(' not in store.group('rhs') for s in stmts):
            out.append(_Helper('stmts', m.group('name'), ret, params, stmts, own, usable))
    out.extend(_macros(text, own_end, start))
    names = Counter(h.name for h in out) + Counter(m.group('name') for m in HELPER_DEF.finditer(text)
                                                    if _helper_params(m.group('params')) is None)
    # Count definitions with unsupported parameters too. They may be overloads.
    out = [h for h in out if names[h.name] == 1]
    context._cache['helpers'] = out
    return out


def _template(part, helper, defined):
    """Build regexes that match one expression or store from helper in the caller.

    Return (pattern, captured names) pairs. Each pattern allows different
    spacing. For a parenthesized parameter that is not followed by '->',
    try separate patterns with and without the parentheses. Pass the captured
    names from earlier stores as defined so repeated uses match the same text.

    A parameter p normally uses capture group h_p. For p->field, capture
    the object in h_p_o for x.field or the pointer in h_p_p for x->field.
    _helper_args turns those captures into &x or x respectively.
    """
    params = {n: t for t, n in helper.params}
    uses = Counter(re.findall(r'(?<![\w.>])[A-Za-z_]\w*', ' '.join(helper.parts)))
    toks = re.findall(r'[A-Za-z_]\w*|\d[\w.]*|->|<<=|>>=|<<|>>|&&|\|\||[-+*/%&|^=!<>]=|\S', part)
    variants = [('', set(defined))]
    k, prev_word = 0, False
    while k < len(toks):
        tok = toks[k]
        wrapped = tok == '(' and k + 2 < len(toks) and toks[k + 1] in params and toks[k + 2] == ')' \
            and not (k + 3 < len(toks) and toks[k + 3] == '->')
        name = toks[k + 1] if wrapped else tok
        member = k > 0 and toks[k - 1] in ('.', '->')
        if name in params and not member:
            ptype = params[name]
            g = 'h_' + name
            arrow = not wrapped and k + 1 < len(toks) and toks[k + 1] == '->' and ptype and ptype.endswith('*')
            if (arrow and g in _seen(variants)) or (not arrow and g + '>' in _seen(variants)):
                return []                                       # read both as p-> and as p: left alone
            out = []
            for pat, seen in variants:
                sep = r'\s*' if not prev_word else r'\s+'
                if arrow:
                    if g + '>' in seen:
                        x = r'(?:(?P=%s_o)\s*\.|(?P=%s_p)\s*->)' % (g, g)
                    else:
                        x = r'(?:(?P<%s_o>[A-Za-z_]\w*(?:\s*(?:\.|->)\s*[A-Za-z_]\w*)*)\s*\.|(?P<%s_p>[A-Za-z_]\w*' \
                            r'(?:\s*(?:\.|->)\s*[A-Za-z_]\w*)*)\s*->)' % (g, g)
                    out.append((pat + sep + x, seen | {g + '>'}))
                    continue
                x = '(?P=%s)' % g if g in seen else '(?P<%s>%s)' % (g, CAPTURE if uses[name] == 1 else SIMPLE_CAPTURE)
                if wrapped:
                    out.append((pat + sep + r'\(\s*' + x + r'\s*\)', seen | {g}))
                out.append((pat + sep + x, seen | {g}))
            # Each optional pair of parentheses can double the number of patterns. Keep at most 16.
            variants = out[:16]
            k += 3 if wrapped else (2 if arrow else 1)
            prev_word = False
            continue
        word = re.match(r'\w', tok) is not None
        sep = r'\s+' if word and prev_word else r'\s*'
        variants = [(pat + sep + re.escape(tok), seen) for pat, seen in variants]
        prev_word = word
        k += 1
    # Drop the three characters of the leading \s* so the match starts at the first token.
    return [(pat[3:] if pat.startswith(r'\s*') else pat, seen) for pat, seen in variants]


def _seen(variants):
    """Return the capture keys shared by all variants. 'h_p>' marks a use of p->."""
    return variants[0][1] if variants else set()


def _pure(text):
    """Check for apparent calls, assignments, increments and decrements.
    Ignore parenthesized text that looks like a type cast."""
    return CALLEE.search(re.sub(r'\(\s*[A-Za-z_][\w \t]*\**\s*\)', ' ', text)) is None \
        and not re.search(r'(?:\+\+|--|<<=|>>=|(?<![=!<>])=(?!=))', text)


def _postfix(text):
    """Whether an expression is a primary or postfix one (a name, a call, a member or an
    element of one, a parenthesized expression), so it can stand anywhere an operand can."""
    e = text.strip()
    if not e or _operators(e) or e[0] in '*&-+!~' or re.match(r'(?:sizeof|new|delete)\b', e):
        return False
    if e.startswith('('):
        close = _split_top(e, 0)
        if re.fullmatch(r'\s*' + TYPE + POINTERS + r'\s*', e[1:close - 1]) and close < len(e):
            return False                                         # a cast
    return True


def _whole_operand(body, s, e, atomic):
    """Check whether body[s:e] can become a call without changing operator grouping.

    If atomic, both the template and the match look like postfix expressions.
    Otherwise require delimiters that separate the match from adjacent operators.
    """
    pre, post = body[:s].rstrip(), body[e:].lstrip()
    if atomic:
        return (not re.search(r'(?:[\w)\].]|->)$', pre) or re.search(r'\b(?:return|case)$', pre) is not None) \
            and not re.match(r'\w', post)
    before = (pre.endswith(('(', ',', '[', '?')) or re.search(r'\breturn$', pre) is not None
              or (pre.endswith('=') and not re.search(r'(?:[=!<>]|<<|>>)=$', pre)))
    return before and post[:1] in (')', ',', ';', ']', '?', ':')


def _collapse_patterns(h, context):
    """Return (is_postfix, compiled patterns) for replacing code with a call to h,
    or None if the helper fails the type or store checks.

    Match consecutive stores with one pattern so captures carry across lines.
    """
    key = ('collapse', h.name)
    if key in context._cache:
        return context._cache[key]
    got = None
    if h.kind in ('expr', 'macro'):
        part = h.parts[0]
        inner = part[1:-1] if _parenthesized(part) else part
        t = _arith_type(part, dict((n, t) for t, n in h.params), context) if h.kind == 'expr' else ''
        if h.kind == 'macro' or (t is not None and (_same_type(t, h.ret) or t == h.ret == 'bool')):
            pats = _template(inner, h, set()) + (_template(part, h, set()) if inner != part else [])
            got = (_postfix(part), [re.compile(p) for p, _ in pats])
    else:
        defined, pieces = set(), []
        for s in h.parts:
            variants = _template(s, h, defined)
            if len(variants) != 1:
                break
            pat, defined = variants[0]
            pieces.append(pat)
        else:
            got = (False, [re.compile(r'(?m)^(?P<indent>[ \t]*)' + r'\s*;[ \t]*\n[ \t]*'.join(pieces) + r'\s*;[ \t]*$')])
    context._cache[key] = got
    return got


def _collapse(body, h, context, types):
    """Places where the body has the code helper h stands for: (start, end, call)."""
    got = _collapse_patterns(h, context)
    if got is None:
        return []
    atomic, pats = got
    out = []
    spans = _literal_spans(body)
    for pat in pats:
        for m in pat.finditer(body):
            if any(a < m.end() and m.start() < b for a, b in spans):
                continue                                        # in or across a comment or a string
            if h.kind == 'stmts':
                if _controlled(body, m.start() + len(m.group('indent'))):
                    continue                                    # the first store is an unbraced if's or loop's body
                args = _helper_args(m, h, types, context, stmts=True)
                if args is not None and not re.search(r'^[ \t]*(?:case\b|default\b|\w+\s*:(?!:))', m.group(0), re.M):
                    out.append((m.start(), m.end(), f'{m.group("indent")}{h.name}({", ".join(args)});'))
                continue
            if not _whole_operand(body, m.start(), m.end(), atomic and _postfix(m.group(0))):
                continue
            args = _helper_args(m, h, types, context, stmts=False)
            if args is not None:
                out.append((m.start(), m.end(), f'{h.name}({", ".join(args)})'))
    return out


def _helper_args(m, h, types, context, stmts):
    """Recover arguments in parameter order from template match m, or return None.

    Reject matches containing volatile locals or parameters, and arguments
    containing macro names or apparent side effects. For a function call,
    check each inferred argument type against the parameter type.

    For stores (stmts), restrict pointer targets to locals or parameters
    in types. Other arguments must be numeric literals or names in types
    whose address the body does not take. A store could otherwise change
    a value before a later statement reads it.
    """
    body = m.string
    volatile = _volatile_names(body, context)
    if volatile & set(re.findall(r'[A-Za-z_]\w*', m.group(0))):
        return None                                             # a call could change the number of volatile reads
    if context and any(re.search(r'^[ \t]*#[ \t]*define[ \t]+%s\b' % re.escape(w), context.text, re.M)
                       for g, v in m.groupdict().items() if g.startswith('h_') and v
                       for w in set(re.findall(r'[A-Za-z_]\w*', v))):
        return None                                             # a macro in an argument can stand for anything
    args = []
    for t, n in h.params:
        g = 'h_' + n
        gd = m.groupdict()
        if gd.get(g + '_o') is not None or gd.get(g + '_p') is not None:
            obj = gd.get(g + '_o')
            a = ('&' + _squash(obj)) if obj is not None else _squash(gd[g + '_p'])
            root = re.match(r'\w+', a.lstrip('&')).group(0)
            if stmts and (not re.fullmatch(r'&?[A-Za-z_]\w*', a) or root not in types):
                return None
            if h.kind != 'macro' and not _same_type(_arith_type(a, types, context), t):
                return None
        elif gd.get(g) is not None:
            a = gd[g].strip()
            if not _pure(a):
                return None
            if stmts and not (re.fullmatch(r'-?\d[\w.]*', a) or (a in types and not re.search(r'(?<!&)&\s*%s\b' % a, body))):
                return None
            if h.kind != 'macro' and not _same_type(_arith_type(a, types, context), t):
                return None
        else:
            return None                                         # a parameter the code does not read
        args.append(a)
    if stmts:
        addressed = {a[1:] for a in args if a.startswith('&')}
        if addressed & set(args):
            return None
    return args


OPERATOR_CHARS = set('+-*/%&|^!=<>:')


def _separate_operators(text, before, after):
    """Keep adjacent operators separate so a minus followed by -x stays subtraction."""
    if before[-1:] in OPERATOR_CHARS and text[:1] in OPERATOR_CHARS:
        text = ' ' + text
    if after[:1] in OPERATOR_CHARS and text[-1:] in OPERATOR_CHARS:
        text += ' '
    return text


def _expand_macro(h, args, volatile, context):
    """Substitute args into the macro body without adding casts or grouping.

    The first regex group matches a parenthesized parameter, the second
    a bare one. Keep parentheses around complex arguments and wherever
    they may belong to a call or cast.
    """
    raw = {p: a for (_, p), a in zip(h.params, args)}
    alt = '|'.join(map(re.escape, raw))

    def put(match):
        arg = raw[match[1] or match[2]]
        before, after = match.string[:match.start()], match.string[match.end():]
        if match[1]:
            call = re.search(r'[\w\])]\s*$', before)
            # A cast operand can start with *p or &x. In (index) & 0xffff the & is binary.
            cast = re.match(r"""\s*(?:[\w(*!~+'"-]|&\s*[A-Za-z_(*])""", after)
            if not _plain_arg(arg, volatile, context) or call or cast:
                return f'({arg})'
        return _separate_operators(arg, before, after)

    new = re.sub(r'\(\s*(%s)\s*\)|(?<![\w.])(?<!->)\b(%s)\b' % (alt, alt), put, h.parts[0])
    return new[1:-1] if _parenthesized(new) and _postfix(new[1:-1]) else new


def _expand_expression(h, args, types, context):
    """Substitute args into the return expression and preserve the helper's
    parameter and return conversions. For a matching pointer type, passing
    &x for p turns p->field into x.field."""
    arrows = {p: a.lstrip('&').strip() + '.' for (t, p), a in zip(h.params, args)
              if re.fullmatch(r'&\s*[A-Za-z_]\w*', a) and _same_type(_arith_type(a, types, context), t)}
    lookup = {p: _cast_arg(a, t, types, context) for (t, p), a in zip(h.params, args)}
    new = _substitute(h.parts[0], lookup, arrows)
    c = re.match(r'\(\s*(?P<t>' + TYPE + POINTERS + r')\s*\)', new)
    if c and _unconst(_normal(c.group('t').replace('*', ' '), c.group('t').count('*'))) == _unconst(h.ret) \
            and _postfix(new[c.end():]):
        return f'({new})'       # already a cast to the return type
    else:
        return f'(({h.ret})({new}))'


def _expand_statements(body, m, end, h, args, types, volatile, context):
    """Expand the standalone call from m.start() to end into indented stores.

    Return (line start, position after semicolon, replacement text), or
    None if the call cannot be expanded as a sequence of statements.
    """
    line_start = body.rfind('\n', 0, m.start()) + 1
    if body[line_start:m.start()].strip() or not re.match(r'\s*;[ \t]*(?:\n|$)', body[end:]):
        return None                                     # not a statement of its own
    if _controlled(body, m.start()):
        return None                                     # the unbraced body of an if or a loop: one statement
    semi = body.index(';', end) + 1
    ok, lookup, arrows = True, {}, {}
    for (t, p), a in zip(h.params, args):
        if t.endswith('*'):
            if not _same_type(_arith_type(a, types, context), t):
                ok = False
                break
            if re.fullmatch(r'&\s*[A-Za-z_]\w*', a):
                arrows[p] = a.lstrip('&').strip() + '.'
            elif re.fullmatch(r'[A-Za-z_]\w*', a) and a not in volatile:
                arrows[p] = a + '->'
            else:
                ok = False
                break
            lookup[p] = a
        else:
            if not (_number_type(a.lstrip('-')) or (a in types and a not in volatile
                                                     and not re.search(r'(?<!&)&\s*%s\b' % a, body))):
                ok = False
                break
            lookup[p] = a if _same_type(_arith_type(a, types, context), t) else f'(({t}){a})'
    # Reject a call that passes both &x and x. An earlier store through &x could change a later read of x.
    if not ok or {v[:-1] for v in arrows.values() if v.endswith('.')} & set(lookup.values()):
        return None
    indent = body[line_start:m.start()]
    lines = []
    for s in h.parts:
        lines.append(f'{indent}{_substitute(s, lookup, arrows)};')
    return line_start, semi, '\n'.join(lines)


def _expand(body, h, context, types):
    """Calls of helper h in the body, each with the code it stands for: (start, end, code)."""
    out = []
    spans = _literal_spans(body)
    volatile = _volatile_names(body, context)
    whole = ' '.join(h.parts)
    conditional = re.search(r'\?|&&|\|\|', whole) is not None
    for m in re.finditer(r'(?<![\w.])(?<!->)%s\s*\(' % re.escape(h.name), body):
        if _in_literal(spans, m.start()):
            continue
        got = _call_args(body, m.end() - 1)
        if got is None:
            continue
        arg_spans, end = got
        args = [body[s:e].strip() for s, e in arg_spans]
        if args == [''] and not h.params:
            args = []
        if len(args) != len(h.params):
            continue
        # Expansion may repeat or skip an argument if its parameter occurs more or less
        # than once or the body contains a conditional operator. Require a plain argument
        # in those cases. Helpers also allow &name when name is outside the volatile set.
        if any((conditional or len(re.findall(_param_name(p) if h.kind != 'macro' else r'\b%s\b' % re.escape(p), whole)) != 1)
               and not _plain_arg(a, volatile, context)
               and not (h.kind != 'macro' and re.fullmatch(r'&\s*[A-Za-z_]\w*', a) and a.lstrip('&').strip() not in volatile)
               for (_, p), a in zip(h.params, args)):
            continue
        if h.kind == 'macro':
            new = _expand_macro(h, args, volatile, context)
            out.append((m.start(), end, _separate_operators(new, body[:m.start()], body[end:])))
        elif h.kind == 'expr':
            out.append((m.start(), end, _expand_expression(h, args, types, context)))
        else:
            change = _expand_statements(body, m, end, h, args, types, volatile, context)
            if change:
                out.append(change)
    return out


def _substitute(text, lookup, arrows):
    """Replace parameters in text in one pass so arguments are never substituted again.

    lookup maps p to its argument text. If arrows contains p, replace the
    whole prefix p-> with arrows[p]. Skip names immediately after '.' or '->'.
    """
    if not lookup:
        return text

    def one(x):
        p, arrow = x.group(1), x.group(2)
        if arrow and p in arrows:
            return arrows[p]
        return lookup[p] + (arrow or '')
    return re.sub(r'(?<![\w.])(?<!->)(%s)\b(\s*->\s*)?' % '|'.join(map(re.escape, lookup)), one, text)


def _cast_arg(a, t, types, context):
    """Return argument a cast to parameter type t if needed. Parenthesize
    compound expressions and macro names even when the types agree."""
    plain = _plain_arg(a, set(), context)
    if _same_type(_arith_type(a, types, context), t):
        return a if plain else f'({a})'
    return f'(({t}){a})' if plain else f'(({t})({a}))'


def mut_existing_helper(body, rng, context=None):
    """Replace an expression or sequence of stores with a call, or expand
    an existing call to a helper or function-like macro.

    To introduce a call, match the helper's code in operand order and
    recover its arguments with _helper_args. For a helper that returns
    an expression, check that its inferred type agrees with the return type.

    To expand a call, substitute arguments into the helper or macro body.
    Preserve function argument and result conversions. Macro expansion
    keeps the grouping specified by the macro. _expand checks arguments
    that the replacement could evaluate more than once or skip.

    Skip same-file return expressions when expanding calls. mut_inline_helper
    handles the static and PRIVATE forms it recognizes. mut_test_field_bit
    handles TEST_FIELD_BIT separately.
    """
    helpers = _helpers(context)
    if not helpers:
        return None
    types = declared_types(body, context)
    cands = []
    words = set(re.findall(r'[A-Za-z_]\w*', body))
    for h in helpers:
        if h.name == 'TEST_FIELD_BIT' or (h.kind != 'macro' and h.words & set(types)):
            continue  # A caller's local can hide a name used by a helper. Macros already resolve names at the call site.
        if h.usable and h.words <= words:
            cands += _collapse(body, h, context, types)
        if not (h.kind == 'expr' and h.own) and h.name in words:
            cands += _expand(body, h, context, types)
    if not cands:
        return None
    s, e, new = rng.choice(cands)
    return body[:s] + new + body[e:]
