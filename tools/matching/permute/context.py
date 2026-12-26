"""Read source declarations, infer expression types and track statement effects.

search.py and batch.py call function_context with the original source and
the body offset from reduced.find_body. typed_mutations.py and helpers.py
use the resulting Context to look up declarations while rewriting the body.
The lookups use patterns and can miss declarations or confuse scopes.
"""
import os
import re

from reduced import _skip_literal, match_brace
from xbe import ROOT

from .mutations import _has_call, _is_simple_statement, _names, _split_top, _starts_statement

KEYWORDS = {'return', 'goto', 'delete', 'else', 'case', 'throw', 'new', 'break', 'continue', 'typedef', 'do', 'if',
            'while', 'for', 'switch', 'sizeof', 'default', 'using', 'namespace', 'operator', 'template', 'public',
            'private', 'protected', 'friend', 'extern', 'inline', 'virtual', 'true', 'false'}
SCALAR_WORDS = {'char', 'byte', 'bool', 'short', 'word', 'long', 'dword', 'int', 'unsigned', 'signed', 'real', 'float',
                'double'}
QUALIFIERS = {'const', 'volatile', 'static', 'struct', 'class', 'union', 'enum'}
TYPE = (r'(?:(?:const|volatile|unsigned|signed|struct|class|union|enum|static)\s+)*'
        r'[A-Za-z_]\w*(?:::[A-Za-z_]\w*)*(?:\s+(?:long|short|int|char|const|volatile)\b)*')
POINTERS = r'(?:\s*\*\s*(?:const\b|volatile\b)?)*'
VARIABLE = re.compile(r'(?P<type>' + TYPE + r')(?P<ptr>' + POINTERS + r')\s*\b(?P<name>[A-Za-z_]\w*)\s*'
                      r'(?P<array>\[[^\]\n]*\])?\s*(?=[=;,)]|$)')
DECLARATION = re.compile(r'^[ \t]*' + VARIABLE.pattern, re.M)
COMPARISONS = {'==', '!=', '<', '>', '<=', '>='}
ASSIGNMENTS = {'=', '+=', '-=', '*=', '/=', '%=', '&=', '|=', '^=', '<<=', '>>='}
# _operators takes the first match, so put each operator before its shorter prefixes.
OPERATORS = ['<<=', '>>=', '->', '&&', '||', '==', '!=', '<=', '>=', '<<', '>>', '+=', '-=', '*=', '/=', '%=', '&=',
             '|=', '^=', '++', '--', '::', '?', ':', '=', '<', '>', '+', '-', '*', '/', '%', '&', '|', '^', ',', '!',
             '~', '.']
LVALUE = r'[A-Za-z_]\w*(?:\s*(?:\.|->)\s*[A-Za-z_]\w*|\s*\[[^\[\]\n]*\])*'
ASSIGNMENT = re.compile(r'^\s*(?P<lhs>' + LVALUE + r')\s*(?P<op><<|>>|[-+*/%&|^])?=(?!=)(?P<rhs>.*);\s*$')
MEMBER_CHAIN = re.compile(r'(?<![\w.])(?<!->)(?P<chain>[A-Za-z_]\w*(?:\s*(?:->|\.)\s*[A-Za-z_]\w*)+)(?!\s*(?:\(|\[|->|\.|\w))')
# Integer type -> (width in bytes, 's' for signed, 'u' for unsigned or 'b' for bool).
WIDTHS = {'char': (1, 's'), 'signed char': (1, 's'), 'byte': (1, 'u'), 'unsigned char': (1, 'u'), 'bool': (1, 'b'),
          'short': (2, 's'), 'word': (2, 'u'), 'unsigned short': (2, 'u'), 'long': (4, 's'), 'int': (4, 's'),
          'dword': (4, 'u'), 'unsigned long': (4, 'u'), 'unsigned int': (4, 'u'), 'unsigned': (4, 'u')}
WIDTH_NAMES = {(1, 's'): 'char', (1, 'u'): 'byte', (2, 's'): 'short', (2, 'u'): 'word', (4, 's'): 'long',
               (4, 'u'): 'dword'}
INT_NAMES = '|'.join(sorted(WIDTHS, key=len, reverse=True))
INT_DECL = re.compile(r'^(?P<indent>[ \t]*)(?P<pre>(?:(?:const|volatile|static)\s+)*)(?P<type>' + INT_NAMES +
                      r')(?P<rest>[ \t]+[A-Za-z_]\w*\s*[;=,].*)$')  # mut_retype_wide skips pointers and arrays
CAST = re.compile(r'(?<![\w)\]])\(\s*(?P<type>' + INT_NAMES + r')\s*(?P<ptr>\**)\s*\)')


class Context:
    """Declarations available to mutations of one function.

    params holds the text between the parameter list's parentheses.
    returns holds the normalized return type. text contains the source
    followed by its headers, for looking up fields, globals and callees.
    own holds the source alone and defaults to text. When known, start is
    the offset just after the function's opening brace in own.
    """

    def __init__(self, params='', returns='', text='', own=None, start=None):
        self.params, self.returns, self.text = params, returns, text
        self.own = text if own is None else own
        self.start = start
        self._cache = {}

    def _find(self, key, pattern, accept=lambda m: True):
        """Cache the first match in self.text that accept allows, or None.
        The key alone identifies the lookup, including its acceptance rule."""
        if key not in self._cache:
            self._cache[key] = next((m for m in re.finditer(pattern, self.text, re.M) if accept(m)), None)
        return self._cache[key]

    def global_type(self, name):
        """Guess a global's type from the first matching declaration, or return None.
        The search also sees declarations inside functions and structures."""
        m = self._find(('global', name), r'^[ \t]*(?:(?:extern|static)[ \t]+)*' + VARIABLE.pattern.replace(
            r'(?P<name>[A-Za-z_]\w*)', re.escape(name)), _declares)
        return _var_type(m) if m else None

    def function_type(self, name):
        """The return type of a function declared or defined in the text, or None."""
        m = self._find(('function', name), r'^[ \t]*(?:(?:extern|static|inline|virtual)[ \t]+)*(?P<type>' + TYPE
                       + r')(?P<ptr>' + POINTERS + r')\s*(?:__\w+\s+)?\b' + re.escape(name) + r'\s*\(', _declares)
        return _var_type(m) if m else None

    def field_type(self, struct, field, depth=0):
        """Return the field's type or None. Follow a single base class at
        each step, up to four levels from the initial lookup at depth zero."""
        if not struct:  # the expression's type is unknown, so there is no structure to look in
            return None
        key = ('field', struct, field)
        if key in self._cache:
            return self._cache[key]
        found = None
        for m in re.finditer(r'\b(?:struct|class|union)\s+' + re.escape(struct) + r'\s*(?::\s*(?:public\s+|private\s+|'
                             r'protected\s+)?(?P<base>[A-Za-z_]\w*)\s*)?\{', self.text):
            try:
                close = match_brace(self.text, m.end() - 1)
            except ValueError:
                continue
            inside = self.text[m.end():close]
            f = re.search(r'^[ \t]*(?P<type>' + TYPE + r')(?P<ptr>' + POINTERS + r')\s*\b' + re.escape(field)
                          + r'\s*(?::\s*\w+\s*)?;', inside, re.M)
            if not f:
                # Also try lists of plain names, as in 'struct { real i, j, k; };'.
                # The empty ptr group lets _var_type handle either pattern.
                f = re.search(r'(?:^|[{;])[ \t]*(?P<type>' + TYPE + r')(?P<ptr>)\s+(?:[A-Za-z_]\w*\s*,\s*)*\b'
                              + re.escape(field) + r'\s*(?:,\s*[A-Za-z_]\w*\s*)*;', inside, re.M)
            if f and f.group('type').split()[0] not in KEYWORDS:
                found = _var_type(f)
            elif m.group('base') and depth < 4:
                found = self.field_type(m.group('base'), field, depth + 1)
            if found:
                break
        self._cache[key] = found
        return found

    def is_type(self, name):
        """Whether name (a word) names a type: a scalar, or one the text declares."""
        if name in SCALAR_WORDS:
            return True
        return self._find(('type', name), r'\b(?:struct|class|union|enum)\s+' + re.escape(name) + r'\b|\btypedef\b[^;]*\b'
                          + re.escape(name) + r'\s*;') is not None


def _declares(m):
    """Reject apparent declarations such as 'return value;' in a named lookup.
    Unlike _is_declaration, these lookups have no 'name' capture group."""
    return m.group('type').split()[0] not in KEYWORDS


def _open_paren(text, close):
    """The index of the '(' that matches the ')' at close, or None."""
    depth = 0
    for i in range(close, -1, -1):
        if text[i] == ')':
            depth += 1
        elif text[i] == '(':
            depth -= 1
            if depth == 0:
                return i
    return None


def _with_includes(text, root, seen):
    """Return text followed by its quoted includes, recursively.
    Look under root/include first, then root/src. Record paths in seen
    so a header contributes its declarations only once."""
    parts = [text]
    for name in re.findall(r'^[ \t]*#[ \t]*include[ \t]*"([^"]+)"', text, re.M):
        for folder in ('include', 'src'):
            path = os.path.normpath(os.path.join(root, folder, name))
            if os.path.isfile(path):
                if path not in seen:
                    seen.add(path)
                    with open(path, encoding='utf-8', errors='replace') as f:
                        parts.append(_with_includes(f.read(), root, seen))
                break
    return '\n'.join(parts)


def function_context(text, start, root=ROOT):
    """Build a Context from the complete source file text and headers under root.
    start is the offset just after the opening brace, as returned by reduced.find_body."""
    head = re.sub(r'\bconst\s*$', '', text[:start - 1].rstrip()).rstrip()
    params = returns = ''
    if head.endswith(')'):
        o = _open_paren(head, len(head) - 1)
        if o is not None:
            params = head[o + 1:-1]
            m = re.match(r'(?P<ret>.*?)[\w:~]+\s*$', head[head.rfind('\n', 0, o) + 1:o])
            if m:
                ret = re.sub(r'\b(?:static|inline|virtual|__\w+)\b', ' ', m.group('ret'))
                returns = _normal(ret.replace('*', ' '), ret.count('*')) if ret.strip() else ''
    return Context(params, returns, _with_includes(text, root, set()), text, start)


def _normal(type_, stars=0):
    """Keep const, drop the other words in QUALIFIERS and append stars pointer
    levels. For example, _normal('const struct s_item', 2) gives 'const s_item **'."""
    words = ' '.join(w for w in type_.split() if w not in QUALIFIERS - {'const'})
    return words + (' ' + '*' * stars if stars else '')


def _pointer(t):
    return t + ('*' if t.endswith('*') else ' *')


def _deref(t):
    return t[:-1].rstrip() if t and t.endswith('*') else None


def _struct_name(t):
    words = [w for w in t.replace('*', ' ').split() if w not in QUALIFIERS]
    return words[-1] if words else None


def _var_type(m):
    """Read the 'type' and 'ptr' groups of a declaration match. Treat an
    array as a pointer to its element type when inferring expression types."""
    t = _normal(m.group('type'), m.group('ptr').count('*'))
    return _pointer(t) if m.groupdict().get('array') else t


def _is_declaration(m):
    return (m.group('type').split()[0] not in KEYWORDS and m.group('type').split()[-1] not in KEYWORDS
            and m.group('name') not in KEYWORDS)


def _decl(t, name):
    return f'{t}{name}' if t.endswith('*') else f'{t} {name}'


def _squash(text):
    return re.sub(r'\s+', '', text)


def _address_taken(text, name):
    """Look for a possible address use of name. The pattern skips 'a && b'
    but also counts bitwise expressions such as 'mask & name'."""
    return re.search(r'(?<!&)&\s*%s\b' % re.escape(name), text) is not None


def _parens(expr):
    """expr, in parentheses unless it is a single operand."""
    return f'({expr})' if _operators(expr) else expr


def _zero_compared(expr):
    """Return (x, operator) for x == 0 or x != 0 when the two-character
    comparison is the only top-level operator. Otherwise return None."""
    ops = _operators(expr)
    if len(ops) == 1 and ops[0][1] in ('==', '!=') and expr[ops[0][0] + 2:].strip() == '0':
        return expr[:ops[0][0]].strip(), ops[0][1]
    return None


def declared_types(body, context=None):
    """Map parameter and local names to inferred types. Parameters take
    precedence, then the first local declaration of each name in any scope."""
    found = {}
    if context is not None and context.params:
        for a, b in _arg_spans(context.params, 0, len(context.params)):
            m = VARIABLE.match(context.params[a:b].strip())
            if m and _is_declaration(m):
                found[m.group('name')] = _var_type(m)
    for m in DECLARATION.finditer(body):
        if _is_declaration(m):
            found.setdefault(m.group('name'), _var_type(m))
    return found


def _arg_spans(text, start, end):
    """(start, end) of each comma-separated part of text[start:end] at nesting depth 0."""
    spans, depth, i, arg_start = [], 0, start, start
    while i < end:
        j = _skip_literal(text, i)
        if j != i:
            i = j
            continue
        c = text[i]
        if c in '([{':
            depth += 1
        elif c in ')]}':
            depth -= 1
        elif c == ',' and depth == 0:
            spans.append((arg_start, i))
            arg_start = i + 1
        i += 1
    spans.append((arg_start, end))
    return spans


def _is_cast(inner):
    """Whether the text between a pair of parentheses reads as a type (a cast) with no context at hand."""
    inner = inner.strip()
    if not re.fullmatch(TYPE + POINTERS, inner):
        return False
    words = inner.replace('*', ' ').split()
    return '*' in inner or words[-1] in SCALAR_WORDS


def _operators(text):
    """Return (index, operator) pairs for top-level binary and ternary
    operators, excluding member access and scope resolution.

    operand records whether an operand can end at the current position.
    A cast still needs an operand, so the '*' in '(long *)*p' is unary.
    """
    out, depth, i, operand = [], 0, 0, False
    while i < len(text):
        j = _skip_literal(text, i)
        if j != i:
            i, operand = j, True
            continue
        c = text[i]
        if c.isspace():
            i += 1
        elif c in '([{':
            if depth == 0 and c == '(' and not operand:
                close = _split_top(text, i)
                if close is not None and _is_cast(text[i + 1:close - 1]):
                    i, operand = close, False
                    continue
            depth += 1
            i += 1
            operand = False
        elif c in ')]}':
            depth -= 1
            i += 1
            operand = True
        elif c.isalnum() or c == '_':
            i = re.compile(r'[\w.]+').match(text, i).end()
            operand = True
        else:
            op = next(o for o in OPERATORS + [c] if text.startswith(o, i))
            if op in ('->', '::', '.'):
                operand = False
            elif op in ('++', '--') and operand:
                pass  # postfix
            else:
                if depth == 0 and operand:
                    out.append((i, op))
                operand = False
            i += len(op)
    return out


def _parenthesized(text):
    text = text.strip()
    return text.startswith('(') and _split_top(text, 0) == len(text)


def expr_type(expr, types, context=None):
    """Guess the type of expr using the name-to-type map from declared_types
    and optional declarations in context. Return None for unknown types and
    unsupported expressions. Arithmetic defaults to long regardless of the
    operand types."""
    e = expr.strip()
    if not e:
        return None
    ops = {op for _, op in _operators(e)}
    if ops & (ASSIGNMENTS | {',', '?', ':'}):
        return None
    if ops & ({'&&', '||'} | COMPARISONS):
        return 'bool'
    if ops:
        return 'long'
    if _parenthesized(e):
        return expr_type(e[1:-1], types, context)
    m = re.match(r'\*\s*\(\s*(?P<type>' + TYPE + r')(?P<ptr>' + POINTERS + r')\s*\)', e)
    if m and m.group('ptr').count('*'):
        return _normal(m.group('type'), m.group('ptr').count('*') - 1)
    if e.startswith('('):
        close = _split_top(e, 0)
        m = re.fullmatch(r'\s*(?P<type>' + TYPE + r')(?P<ptr>' + POINTERS + r')\s*', e[1:close - 1])
        if m and (m.group('ptr').count('*') or (context and context.is_type(_struct_name(m.group('type'))))
                  or _struct_name(m.group('type')) in SCALAR_WORDS):
            return _var_type(m)
        return None
    if e.startswith('!'):
        return 'bool'
    if e.startswith(('-', '~')):
        return 'long'
    if e.startswith('&'):
        t = expr_type(e[1:], types, context)
        return _pointer(t) if t else None
    if e.startswith('*'):
        return _deref(expr_type(e[1:], types, context))
    if re.fullmatch(r'\d[\w.]*', e):
        return 'real' if re.search(r'\.|^\d+f$', e) and not e.startswith('0x') else 'long'
    if e in ('true', 'false'):
        return 'bool'
    if e == 'NONE':
        return 'long'
    return _named_type(e, types, context)


def _named_type(e, types, context):
    """Look up a call's return type or follow a variable through subscripts
    and fields. Each subscript or '->' removes one pointer level. Return
    None for a void call or a step whose type cannot be inferred."""
    m = re.fullmatch(r'(?P<name>[A-Za-z_]\w*)\s*\((?P<args>.*)\)', e, re.S)
    if m:
        if _split_top(e, m.start('args') - 1) != len(e) or context is None:
            return None
        t = context.function_type(m.group('name'))
        return None if t == 'void' else t
    m = re.fullmatch(r'(?P<root>[A-Za-z_]\w*)(?P<rest>(?:\s*(?:\.|->)\s*[A-Za-z_]\w*|\s*\[[^\[\]]*\])*)', e)
    if not m:
        return None
    t = types.get(m.group('root')) or (context.global_type(m.group('root')) if context else None)
    for step in re.finditer(r'\[[^\[\]]*\]|(?P<op>\.|->)\s*(?P<field>[A-Za-z_]\w*)', m.group('rest')):
        if t is None:
            return None
        if step.group('op') is None:
            t = _deref(t)
            continue
        if step.group('op') == '->':
            t = _deref(t)
        if t is None or t.endswith('*') or context is None:
            return None
        t = context.field_type(_struct_name(t), step.group('field'))
    return t


def _scalar(t):
    return t is not None and (t.endswith('*') or _struct_name(t) in SCALAR_WORDS)


def _indent_unit(body):
    return '\t' if re.search(r'^\t', body, re.M) else '    '


def _indent(line):
    return line[:len(line) - len(line.lstrip())]


def _indented(text_lines, unit):
    return [unit + l if l.strip() else l for l in text_lines]


def _outdented(text_lines, unit):
    return [l[len(unit):] if l.startswith(unit) else l for l in text_lines]


def _block_lines(text):
    """The lines of text, without the blank ones it starts and ends with."""
    lines = text.split('\n')
    while lines and not lines[0].strip():
        lines.pop(0)
    while lines and not lines[-1].strip():
        lines.pop()
    return lines


def _skip_space(text, i):
    """The index of the next character at or after i outside whitespace and comments."""
    while i < len(text):
        if text[i].isspace():
            i += 1
        elif text.startswith(('//', '/*'), i):
            i = _skip_literal(text, i)
        else:
            break
    return i


def _keyword_before(body, pos):
    """(keyword, its index) of the control statement whose head ends right
    before pos: 'if', 'while', 'for' or 'switch' with its condition, or
    'else' or 'do'; (None, None) when there is none."""
    i = pos - 1
    while i >= 0 and body[i].isspace():
        i -= 1
    if i < 0:
        return None, None
    if body[i] == ')':
        o = _open_paren(body, i)
        m = re.search(r'\b(if|while|for|switch)\s*$', body[:o]) if o is not None else None
    else:
        m = re.search(r'\b(else|do)$', body[:i + 1])
    return (m.group(1), m.start(1)) if m else (None, None)


def _controlled(body, pos):
    """Whether the statement at pos is the whole body of an if, else, for, while or do without braces."""
    return _keyword_before(body, pos)[0] in ('if', 'while', 'for', 'else', 'do')


def _line_start(lines, i):
    """Offset after line i's indentation in the body joined with one newline per line break."""
    return sum(len(l) + 1 for l in lines[:i]) + len(_indent(lines[i]))


def _opens_statement(lines, i):
    """Whether line i starts a statement before which we can insert a declaration.
    For an unbraced control body, _insert_before wraps both statements in braces."""
    return _starts_statement(lines, i) or _controlled('\n'.join(lines), _line_start(lines, i))


def _needs_braces(lines, i):
    """Whether to wrap the new declaration and line i in a block.

    Keep both statements under the same control statement or label.
    Also limit the new variable's scope when inserting before a non-declaration
    directly inside a switch, so a later case cannot skip its initialization.
    """
    body, pos = '\n'.join(lines), _line_start(lines, i)
    if _controlled(body, pos) or not _starts_statement(lines, i, labels=False):
        return True
    o = _enclosing(body, pos, _brace_map(body))
    d = DECLARATION.match(lines[i])
    return o is not None and _block_kind(body, o) == 'switch' and not (d and _is_declaration(d))


def _insert_before(lines, i, new, unit):
    """Inserts the lines new before line i, with braces around them and line i
    when _needs_braces says so (line i must then be a whole statement)."""
    if _needs_braces(lines, i):
        if not lines[i].rstrip().endswith(';'):
            raise ValueError(f'line {i} is not a whole statement')
        ind = _indent(lines[i])
        outer = ind[:-len(unit)] if ind.endswith(unit) else ind
        lines[i:i + 1] = [outer + '{', *new, lines[i], outer + '}']
    else:
        lines[i:i] = new


def _statement_line(line):
    s = line.strip()
    return _is_simple_statement(line) or (re.match(r'return\b', s) is not None and s.endswith(';'))


def _effects(stmt):
    """Estimate a simple statement's effects for _reorderable. Return the
    names written, member or subscript targets written without whitespace,
    names read and a flag for a possible call. Count increments, decrements
    and possible address uses as writes."""
    s = stmt.strip()
    writes, memory = set(), set()
    m = DECLARATION.match(stmt)
    a = ASSIGNMENT.match(s)
    if m and _is_declaration(m):
        writes.add(m.group('name'))
        reads = _names(stmt[m.end('name'):])
    elif a:
        lhs = a.group('lhs')
        if re.fullmatch(r'[A-Za-z_]\w*', lhs):
            writes.add(lhs)
            reads = _names(a.group('rhs')) | ({lhs} if a.group('op') else set())
        else:
            memory.add(_squash(lhs))
            reads = _names(lhs) | _names(a.group('rhs'))
    else:
        reads = _names(s)
    writes |= {x or y for x, y in re.findall(r'(?:\+\+|--)\s*([A-Za-z_]\w*)|([A-Za-z_]\w*)\s*(?:\+\+|--)', s)}
    writes |= set(re.findall(r'(?<!&)&\s*([A-Za-z_]\w*)\b(?!\s*(?:->|\.|\[))', s))
    return writes, memory, reads, _has_call(s)


def _reorderable(a, b):
    """Whether the two statements pass the checks for swapping them.
    Reject two calls, conflicting reads and writes of names, and a store
    whose target text occurs in the other statement. Different expressions
    can still refer to the same memory."""
    wa, ma, ra, ca = _effects(a)
    wb, mb, rb, cb = _effects(b)
    if (ca and cb) or wa & (wb | rb) or wb & (wa | ra):
        return False
    flat_a, flat_b = _squash(a), _squash(b)
    return not any(x in flat_b for x in ma) and not any(x in flat_a for x in mb)


def _brace_map(body):
    """Map each matched brace's offset to its partner's offset in both
    directions. Ignore braces in comments, strings and character literals."""
    pairs, stack, i = {}, [], 0
    while i < len(body):
        j = _skip_literal(body, i)
        if j != i:
            i = j
            continue
        if body[i] == '{':
            stack.append(i)
        elif body[i] == '}' and stack:
            o = stack.pop()
            pairs[o], pairs[i] = i, o
        i += 1
    return pairs


def _block_kind(body, open_):
    """What the '{' at open_ opens: 'if', 'else', 'while', 'for', 'switch', 'do', 'block' or 'other'."""
    keyword, _ = _keyword_before(body, open_)
    before = body[:open_].rstrip()
    return keyword or ('block' if not before or before[-1] in ';{}:' else 'other')


def _enclosing(body, pos, pairs):
    """The '{' of the innermost block around pos, or None."""
    best = None
    for o, c in pairs.items():
        if body[o] == '{' and o < pos < c and (best is None or o > best):
            best = o
    return best


def _unconst(t):
    """Normalize a type for comparison by removing const and spaces before
    pointer stars. An unknown type becomes the empty string."""
    return re.sub(r'\s+', ' ', re.sub(r'\bconst\b', ' ', t or '')).replace(' *', '*').strip()


def _in_literal(spans, pos):
    return any(a <= pos < b for a, b in spans)
