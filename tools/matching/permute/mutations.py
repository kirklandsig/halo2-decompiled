"""Generate variants of a C++ function body without looking up types.

Start with MUTATIONS and WEIGHTS at the end of the file to see which
rewrites typed_mutations.mutate can choose. Each takes the text between
the function's braces and a random generator. It returns the rewritten
body or None if it finds no candidate. Review each diff before keeping it
because some rewrites change what the function does.

context.py, helpers.py and typed_mutations.py share the parsing and
statement checks here. See _after_paren, _arg_spans and _literal_spans
for scanning C++ text and _names, _has_call and _is_simple_statement
for analyzing statements.
"""
import re

from reduced import match_brace, skip_comment_or_literal

INT_TYPES = ['long', 'int', 'short', 'unsigned long', 'dword']
CHAR_TYPES = ['char', 'byte']
NOT_NAMES = {'long', 'int', 'short', 'unsigned', 'char', 'byte', 'dword', 'word', 'const', 'void', 'static', 'sizeof',
             'float', 'real', 'double', 'struct', 'return'}
STATEMENT_STOP = ('for', 'while', 'if', 'else', 'do', 'return', 'break', 'continue', 'goto', 'switch', 'case')


OPERAND = (r'(?:\([A-Za-z_][\w \t\*]*\))?~?(?:\([^()\n]*\)|[A-Za-z_]\w*(?:(?:\.|->)[A-Za-z_]\w*)*(?:\[[^\]\n]*\])?'
           r'|\d\w*)')
COMMUTATIVE = ['+', '*', '&', '|', '^', '==', '!=']
FLIPPED = {'<': '>', '>': '<', '<=': '>=', '>=': '<='}
BINARY = re.compile(r'(?P<a>' + OPERAND + r')\s*(?P<op><=|>=|==|!=|[-+*&|^<>])\s*(?P<b>'
                    + OPERAND + r')(?=\s*[;,)])')
GUARD_BEFORE = re.compile(r'(?:^|[(=,;{\n]|\breturn)[ \t]*$')


def binary_spans(text):
    """Return matches for a complete 'A op B' expression with simple operands.

    Check the delimiters on both sides to avoid matching part of a longer expression.
    """
    spans = []
    for m in BINARY.finditer(text):
        if GUARD_BEFORE.search(text[:m.start('a')]):
            spans.append(m)
    return spans


def mut_swap_operands(body, rng):
    """Swap the operands of a commutative operator or reverse a comparison such as 'a < b' to 'b > a'."""
    spans = [m for m in binary_spans(body) if m.group('op') in COMMUTATIVE or m.group('op') in FLIPPED]
    if not spans:
        return None
    m = rng.choice(spans)
    op = m.group('op')
    new = f"{m.group('b')} {FLIPPED.get(op, op)} {m.group('a')}"
    return body[:m.start()] + new + body[m.end('b'):]


def _names(stmt):
    return {n for n in re.findall(r'[A-Za-z_]\w*', stmt) if n not in NOT_NAMES}


def _has_call(stmt):
    return re.search(r'\b(?!sizeof\b)\w+\s*\(', stmt) is not None


def _is_simple_statement(line):
    s = line.strip()
    return (s.endswith(';') and not s.startswith('//') and '{' not in s and '}' not in s
            and not re.match(r'(?:' + '|'.join(STATEMENT_STOP) + r')\b', s))


def mut_reorder(body, rng):
    """Swap adjacent statements at the same indentation if they share no names and at most one has a call."""
    lines = body.split('\n')
    pairs = []
    for i in range(len(lines) - 1):
        a, b = lines[i], lines[i + 1]
        if not (_is_simple_statement(a) and _is_simple_statement(b)):
            continue
        if len(a) - len(a.lstrip()) != len(b) - len(b.lstrip()):
            continue
        if _names(a) & _names(b) or (_has_call(a) and _has_call(b)):
            continue
        pairs.append(i)
    if not pairs:
        return None
    i = rng.choice(pairs)
    lines[i], lines[i + 1] = lines[i + 1], lines[i]
    return '\n'.join(lines)


DECL = re.compile(r'^(?P<indent>[ \t]*)(?P<type>unsigned long|long|int|short|dword|char|byte)(?P<rest>[ \t]+\w+\s*[;=].*)$')


def mut_retype(body, rng):
    """Change one local's declared type to another in CHAR_TYPES or INT_TYPES, whichever contains it."""
    lines = body.split('\n')
    idx = [i for i, l in enumerate(lines) if DECL.match(l)]
    if not idx:
        return None
    i = rng.choice(idx)
    m = DECL.match(lines[i])
    family = CHAR_TYPES if m.group('type') in CHAR_TYPES else INT_TYPES
    choices = [t for t in family if t != m.group('type')]
    lines[i] = m.group('indent') + rng.choice(choices) + m.group('rest')
    return '\n'.join(lines)


def _paren_groups(line):
    """Indices of the opening and closing parentheses of each group that looks like arithmetic."""
    out, stack = [], []
    for i, ch in enumerate(line):
        if ch == '(':
            stack.append(i)
        elif ch == ')' and stack:
            s = stack.pop()
            inner = line[s + 1:i]
            before = line[:s].rstrip()
            if re.search(r'[-+*&|^/%<>]', inner) and not re.fullmatch(r'[\w \t\*]+', inner) \
                    and not (before and (before[-1].isalnum() or before[-1] == '_')):
                out.append((s, i))
    return out


def _fresh_temp(body):
    n = 0
    while re.search(r'\btmp%d\b' % n, body):
        n += 1
    return f'tmp{n}'


def mut_introduce_temp(body, rng):
    """Move a parenthesized or binary expression into a new integer local just above its statement."""
    lines = body.split('\n')
    cands = []
    for i, line in enumerate(lines):
        s = line.strip()
        if not _is_simple_statement(line) and not s.startswith('return'):
            continue
        if not s.endswith(';'):
            continue
        for a, b in _paren_groups(line):
            cands.append((i, a, b + 1, line[a + 1:b]))
        for m in binary_spans(line):
            cands.append((i, m.start(), m.end(), m.group(0)))
    if not cands:
        return None
    i, a, b, expr = rng.choice(cands)
    name = _fresh_temp(body)
    line = lines[i]
    indent = line[:len(line) - len(line.lstrip())]
    lines[i:i + 1] = [f'{indent}{rng.choice(["long", "dword", "int"])} {name} = {expr};',
                      line[:a] + name + line[b:]]
    return '\n'.join(lines)


TEMP_DECL = re.compile(r'^[ \t]*(?P<type>long|int|dword|unsigned long|[\w ]+\*)[ \t]*(?P<name>\w+)\s*=\s*(?P<expr>[^;]+);\s*$')


def mut_inline_temp(body, rng):
    """Replace a local's sole use with its initializer and remove the declaration."""
    lines = body.split('\n')
    cands = []
    for i, line in enumerate(lines):
        m = TEMP_DECL.match(line)
        if not m or m.group('type').split()[0] == 'return':
            continue
        name, expr = m.group('name'), m.group('expr').strip()
        word = re.compile(rf'\b{name}\b')
        uses = [j for j, other in enumerate(lines) if j != i and word.search(other)]
        if len(uses) != 1 or uses[0] < i:
            continue
        j = uses[0]
        # One line can contain several uses. Count the declaration and exactly one use.
        if len(word.findall(body)) != 2:
            continue
        if re.search(r'\b%s\b\s*(?:[-+*&|^]?=[^=]|\+\+|--)' % name, lines[j]):
            continue
        # Inlining delays evaluation. Reject calls or mentions of names in the initializer
        # on lines between the declaration and the use.
        deps = _names(expr)
        if any(deps & _names(l) for l in lines[i + 1:j]) or any(_has_call(l) for l in lines[i + 1:j]):
            continue
        if not word.search(lines[j].split('//')[0]) or lines[j].lstrip().startswith(('for', 'while')):
            continue
        cands.append((i, j, name, expr))
    if not cands:
        return None
    i, j, name, expr = rng.choice(cands)
    simple = re.fullmatch(r'[\w.\->]+|\([^()]*\)', expr) is not None
    lines[j] = re.sub(r'\b%s\b' % name, (expr if simple else f'({expr})').replace('\\', '\\\\'), lines[j])
    del lines[i]
    return '\n'.join(lines)


def _after_paren(text, start):
    """Return the index after the matching ')' or None. Skip comments and quoted text."""
    depth, i = 0, start
    while i < len(text):
        j = skip_comment_or_literal(text, i)
        if j != i:
            i = j
            continue
        if text[i] == '(':
            depth += 1
        elif text[i] == ')':
            depth -= 1
            if depth == 0:
                return i + 1
        i += 1
    return None


def _negate(cond):
    cond = cond.strip()
    m = re.fullmatch(r'(?P<a>[^<>=!&|()]+?)\s*(?P<op>==|!=|<=|>=|<|>)\s*(?P<b>[^<>=!&|()]+)', cond)
    if m and '->' not in cond:
        inverse = {'==': '!=', '!=': '==', '<': '>=', '>': '<=', '<=': '>', '>=': '<'}[m.group('op')]
        return f"{m.group('a')} {inverse} {m.group('b')}"
    m = re.fullmatch(r'!\s*(\w+)', cond)
    if m:
        return m.group(1)
    m = re.fullmatch(r'!\s*\((.*)\)', cond)
    if m and _after_paren(cond, cond.index('(')) == len(cond):
        return m.group(1)
    return f'!({cond})'


def mut_swap_if_else(body, rng):
    """Negate the condition and exchange the contents of two braced if/else branches."""
    cands = []
    for m in re.finditer(r'\bif\s*\(', body):
        branch = _braced_if(body, m)
        if branch is None:
            continue
        cond, end, k, close = branch
        e = re.compile(r'\s*else\s*\{').match(body, close + 1)
        if not e:
            continue
        eopen = e.end() - 1
        cands.append((m, cond, end, k, close, eopen, match_brace(body, eopen)))
    if not cands:
        return None
    m, cond, end, k, close, eopen, eclose = rng.choice(cands)
    then, other = body[k + 1:close], body[eopen + 1:eclose]
    gap = body[end:k]
    mid = body[close + 1:eopen]
    return (body[:m.end()] + _negate(cond) + ')' + gap + '{' + other + '}' + mid + '{' + then + '}'
            + body[eclose + 1:])


FOR = re.compile(r'^(?P<indent>[ \t]*)for\s*\((?P<init>[^;{}]*);(?P<cond>[^;{}]*);(?P<inc>[^;{}]*)\)\s*\{\s*$')


def mut_for_while(body, rng):
    """Move the initializer and increment out of a for header to make a while loop, or vice versa.
    Skip loops with continue because it skips a trailing increment but runs a for header's increment."""
    lines = body.split('\n')
    cands = []
    for i, line in enumerate(lines):
        m = FOR.match(line)
        if m and m.group('cond').strip() and m.group('inc').strip():
            close = _closing_line(lines, i)
            if close is not None and not any(re.search(r'\bcontinue\b', l) for l in lines[i + 1:close]):
                cands.append(('for', i, close))
        if re.match(r'^[ \t]*while\s*\(.*\)\s*\{\s*$', line) and i > 0 and _is_simple_statement(lines[i - 1]):
            close = _closing_line(lines, i)
            if close is None or close - 1 <= i or not _is_simple_statement(lines[close - 1]):
                continue
            last = lines[close - 1].strip()
            if re.fullmatch(r'(?:\w+(?:\+\+|--)|(?:\+\+|--)\w+|\w+\s*[-+]=\s*[\w.]+);', last) \
                    and not any(re.search(r'\bcontinue\b', l) for l in lines[i + 1:close]):
                cands.append(('while', i, close))
    if not cands:
        return None
    kind, i, close = rng.choice(cands)
    if kind == 'for':
        m = FOR.match(lines[i])
        ind = m.group('indent')
        inc = m.group('inc').strip()
        lines[close:close] = [f'{ind}\t{inc};']
        lines[i:i + 1] = ([f'{ind}{m.group("init").strip()};'] if m.group('init').strip() else []) + \
                         [f'{ind}while ({m.group("cond").strip()}) {{']
        return '\n'.join(lines)
    w = re.match(r'^([ \t]*)while\s*\((.*)\)\s*\{\s*$', lines[i])
    init = lines[i - 1].strip().rstrip(';')
    inc = lines[close - 1].strip().rstrip(';')
    ind = w.group(1)
    new = [f'{ind}for ({init}; {w.group(2)}; {inc}) {{']
    lines[i - 1:close] = new + lines[i + 1:close - 1]
    return '\n'.join(lines)


def _closing_line(lines, i):
    depth = 0
    for k in range(i, len(lines)):
        depth += lines[k].count('{') - lines[k].count('}')
        if depth == 0:
            return k
    return None


COMPOUND = re.compile(r'^(?P<indent>[ \t]*)(?P<lhs>[A-Za-z_][\w.\->\[\]]*)\s*(?P<op>[-+*&|^])=\s*(?P<rhs>[^;=]+);\s*$')
EXPANDED = re.compile(r'^(?P<indent>[ \t]*)(?P<lhs>[A-Za-z_][\w.\->\[\]]*)\s*=\s*(?P=lhs)\s*(?P<op>[-+*&|^])\s*(?P<rhs>[^;=]+);\s*$')


def mut_compound(body, rng):
    """Expand a compound assignment such as 'x += y;' to 'x = x + y;', or fold it back."""
    lines = body.split('\n')
    cands = []
    for i, line in enumerate(lines):
        for kind, pat in (('expand', COMPOUND), ('fold', EXPANDED)):
            m = pat.match(line)
            if m and '++' not in line and '--' not in line:
                rhs = m.group('rhs').strip()
                if kind == 'fold' and not re.fullmatch(r'%s|\([^()]*\)' % OPERAND, rhs):
                    continue
                cands.append((kind, i, m))
    if not cands:
        return None
    kind, i, m = rng.choice(cands)
    ind, lhs, op, rhs = m.group('indent'), m.group('lhs'), m.group('op'), m.group('rhs').strip()
    if kind == 'expand':
        wrapped = rhs if re.fullmatch(OPERAND, rhs) else f'({rhs})'
        lines[i] = f'{ind}{lhs} = {lhs} {op} {wrapped};'
    else:
        if rhs.startswith('(') and rhs.endswith(')') and _after_paren(rhs, 0) == len(rhs):
            rhs = rhs[1:-1]
        lines[i] = f'{ind}{lhs} {op}= {rhs};'
    return '\n'.join(lines)


STEP = re.compile(r'(?:(?<=^)|(?<=;)|(?<=\n))(?P<pre>[ \t]*)'
                  r'(?:(?P<a>\+\+|--)(?P<n1>[A-Za-z_]\w*)|(?P<n2>[A-Za-z_]\w*)(?P<b>\+\+|--))'
                  r'(?=[ \t]*(?P<end>[;)]))')


def mut_increment(body, rng):
    """Exchange prefix and postfix ++ or --, or turn += 1 and -= 1 into postfix steps.
    When both rewrites apply, choose the assignment rewrite 30% of the time."""
    spans = list(STEP.finditer(body))
    unit_assignments = list(re.finditer(r'(?m)^(?P<pre>[ \t]*)(?P<n>[A-Za-z_]\w*)\s*(?P<s>[-+])=\s*1;', body))
    if not spans and not unit_assignments:
        return None
    if unit_assignments and (not spans or rng.random() < 0.3):
        m = rng.choice(unit_assignments)
        return body[:m.start()] + f'{m.group("pre")}{m.group("n")}{m.group("s")}{m.group("s")};' + body[m.end():]
    # Give a for-header step twice the weight. Keep the extra choices last for reproducible seeds.
    headers = [m for m in spans if m.start() and body[m.start() - 1] == ';' and m.group('end') == ')']
    m = rng.choice(spans + headers)
    if m.group('a'):
        new = f'{m.group("pre")}{m.group("n1")}{m.group("a")}'
    else:
        new = f'{m.group("pre")}{m.group("b")}{m.group("n2")}'
    return body[:m.start()] + new + body[m.end():]


DECL_INIT = re.compile(r'^(?P<indent>[ \t]*)(?P<type>unsigned long|long|int|short|dword|char|byte|[\w ]+\*)[ \t]*(?P<name>\w+)\s*=\s*(?P<expr>[^;]+);\s*$')
DECL_ONLY = re.compile(r'^(?P<indent>[ \t]*)(?P<type>unsigned long|long|int|short|dword|char|byte|[\w ]+\*)[ \t]*(?P<name>\w+);\s*$')


def mut_split_decl(body, rng):
    """Split an initialized declaration into a declaration and assignment, or combine the two."""
    lines = body.split('\n')
    cands = []
    for i, l in enumerate(lines):
        m = DECL_INIT.match(l)
        if m and not m.group('type').strip().startswith(('return', 'else')):
            cands.append(('split', i, m))
        m = DECL_ONLY.match(l)
        if m and i + 1 < len(lines):
            n = re.match(r'^[ \t]*%s\s*=\s*([^;]+);\s*$' % m.group('name'), lines[i + 1])
            if n:
                cands.append(('merge', i, m))
    if not cands:
        return None
    kind, i, m = rng.choice(cands)
    ind, name = m.group('indent'), m.group('name')
    if kind == 'split':
        lines[i:i + 1] = [f'{ind}{m.group("type").strip()} {name};', f'{ind}{name} = {m.group("expr").strip()};']
    else:
        n = re.match(r'^[ \t]*%s\s*=\s*([^;]+);\s*$' % name, lines[i + 1])
        lines[i:i + 2] = [f'{ind}{m.group("type").strip()} {name} = {n.group(1).strip()};']
    return '\n'.join(lines)


# Try other ways to express assignments and conditions that the original compiler may generate differently.

LOOSER = {'&&': {'||', '?', ',', '='}, '||': {'?', ',', '='}}   # operators that bind more loosely than the key


def _top_level(text):
    """Return (operator, index) pairs for top-level &&, ||, ?, commas and assignments.
    Record every assignment as '=' at the index of its equals sign, including += and <<=.
    Skip quoted text and comments."""
    found, depth, i = [], 0, 0
    while i < len(text):
        j = skip_comment_or_literal(text, i)
        if j != i:
            i = j
            continue
        c = text[i]
        if c in '([{':
            depth += 1
        elif c in ')]}':
            depth -= 1
        elif depth == 0:
            if text.startswith(('&&', '||'), i):
                found.append((text[i:i + 2], i))
                i += 2
                continue
            if c in '?,':
                found.append((c, i))
            elif c == '=':
                if text.startswith('==', i):
                    i += 2
                    continue
                before = text[max(i - 2, 0):i]
                if before[-1:] not in ('!', '<', '>') or before in ('<<', '>>'):
                    found.append(('=', i))
        i += 1
    return found


def _split_logical(cond, op):
    """Split cond at top-level occurrences of op ('&&' or '||') and return the stripped operands.
    Return None if op is absent, an operand is empty or a top-level operator binds more loosely."""
    ops = _top_level(cond)
    if any(o in LOOSER[op] for o, _ in ops):
        return None
    cuts = [i for o, i in ops if o == op]
    if not cuts:
        return None
    # Each operand starts after the preceding two-character operator and ends before the next.
    parts = [cond[a:b].strip() for a, b in zip([0] + [i + 2 for i in cuts], cuts + [len(cond)])]
    return parts if all(parts) else None


def _wrap(text, op):
    """Parenthesize text if a top-level operator in it binds more loosely than op."""
    return f'({text})' if any(o in LOOSER[op] for o, _ in _top_level(text)) else text


def _plain_literal(text):
    """True for the zero and one literals allowed in a chain of assignments through a bool or narrow integer."""
    return text in ('0', '1', 'true', 'false')


PLACE = r'[A-Za-z_]\w*(?:(?:\.|->)[A-Za-z_]\w*|\[\w+\])?'


def _independent(x, y):
    """Check for a direct dependency between two assignment targets, such as p and p->x.
    Return True if both match PLACE and neither bare name occurs in the other target.
    This check cannot detect aliases."""
    if not (re.fullmatch(PLACE, x) and re.fullmatch(PLACE, y)):
        return False
    return not any(re.fullmatch(r'[A-Za-z_]\w*', p) and p in _names(q) for p, q in ((x, y), (y, x)))


def _starts_statement(lines, i, labels=True):
    """Use the preceding line to guess whether line i starts a separate statement.
    Skip blank lines and // comments. Pass labels=False when inserting a declaration
    to rule out a position immediately after a label."""
    before = next((l.strip() for l in reversed(lines[:i]) if l.strip() and not l.strip().startswith('//')), ';')
    if before.endswith(':') and labels:
        return re.fullmatch(r'(?:case\b[^:]*|default|\w+)\s*:', before) is not None
    return before.endswith((';', '{', '}'))


CHAIN = re.compile(r'^(?P<indent>[ \t]*)(?P<a>[A-Za-z_][\w.\->\[\]]*)\s*=\s*(?P<b>[A-Za-z_][\w.\->\[\]]*)\s*=\s*'
                   r'(?P<v>\w+)\s*;\s*$')
PLAIN = re.compile(r'^(?P<indent>[ \t]*)(?P<a>[A-Za-z_][\w.\->\[\]]*)\s*=\s*(?P<v>\w+)\s*;\s*$')


def mut_chain_assign(body, rng):
    """Split a chained assignment into two stores or combine two stores into a chain.

    The chain 'a = b = 0' stores to b first. Separate stores can go in either
    order. Use only 0, 1, true and false so conversion through a bool or
    narrow integer leaves the value unchanged.
    """
    lines = body.split('\n')
    cands = []
    for i, line in enumerate(lines):
        if not _starts_statement(lines, i):
            continue
        m = CHAIN.match(line)
        if m and _plain_literal(m.group('v')) and _independent(m.group('a'), m.group('b')):
            cands.append(('split', i))
        m = PLAIN.match(line)
        if m and _plain_literal(m.group('v')) and i + 1 < len(lines):
            n = PLAIN.match(lines[i + 1])
            if n and n.group('indent') == m.group('indent') and n.group('v') == m.group('v') \
                    and _independent(m.group('a'), n.group('a')):
                cands.append(('merge', i))
    if not cands:
        return None
    kind, i = rng.choice(cands)
    if kind == 'split':
        m = CHAIN.match(lines[i])
        order = rng.choice([(m.group('b'), m.group('a')), (m.group('a'), m.group('b'))])
        lines[i:i + 1] = [f'{m.group("indent")}{x} = {m.group("v")};' for x in order]
    else:
        m, n = PLAIN.match(lines[i]), PLAIN.match(lines[i + 1])
        first, second = rng.choice([(m, n), (n, m)])
        lines[i:i + 2] = [f'{m.group("indent")}{first.group("a")} = {second.group("a")} = {m.group("v")};']
    return '\n'.join(lines)


def _if_head(line):
    """(indent, condition, rest of the line) if the line starts with a complete 'if (...)', else None."""
    m = re.match(r'^([ \t]*)if\s*\(', line)
    end = _after_paren(line, m.end() - 1) if m else None
    return (m.group(1), line[m.end():end - 1], line[end:]) if end else None


def mut_bool_flag(body, rng):
    """Introduce or inline a bool flag for an if condition containing &&.

    For 'a && b', start the flag at false and assign b only if a is true.
    Test the flag in place of the original condition.
    """
    lines = body.split('\n')
    cands = []
    for i, line in enumerate(lines):
        h = _if_head(line)
        if h and h[2].strip() in ('', '{') and _split_logical(h[1], '&&'):
            if _starts_statement(lines, i, labels=False):
                cands.append(('name', i))
        m = re.match(r'^([ \t]*)bool\s+(flag\d+)\s*=\s*false;\s*$', line)
        if m and i + 3 < len(lines) and len(re.findall(r'\b%s\b' % m.group(2), body)) == 3:
            a = _if_head(lines[i + 1])
            b = re.match(r'^[ \t]*%s\s*=\s*([^;]+);\s*$' % m.group(2), lines[i + 2])
            c = _if_head(lines[i + 3])
            if a and b and c and a[2].strip() == '' and c[1].strip() == m.group(2):
                cands.append(('inline', i))
    if not cands:
        return None
    kind, i = rng.choice(cands)
    if kind == 'name':
        ind, cond, rest = _if_head(lines[i])
        parts = _split_logical(cond, '&&')
        n = 0
        while re.search(r'\bflag%d\b' % n, body):
            n += 1
        lines[i:i + 1] = [f'{ind}bool flag{n} = false;', f'{ind}if ({parts[0]})',
                          f'{ind}\tflag{n} = {" && ".join(parts[1:])};', f'{ind}if (flag{n}){rest}']
    else:
        ind = re.match(r'^[ \t]*', lines[i]).group(0)
        first = _if_head(lines[i + 1])[1].strip()
        second = re.match(r'^[ \t]*\w+\s*=\s*([^;]+);', lines[i + 2]).group(1).strip()
        rest = _if_head(lines[i + 3])[2]
        lines[i:i + 4] = [f'{ind}if ({_wrap(first, "&&")} && {_wrap(second, "&&")}){rest}']
    return '\n'.join(lines)


def _braced_if(body, m):
    """Given a match ending in 'if (', return (condition, index after ')', index of '{', index of '}').
    Return None if the condition has no closing ')' or the branch has no opening brace."""
    end = _after_paren(body, m.end() - 1)
    if end is None:
        return None
    k = end
    while k < len(body) and body[k] in ' \t\r\n':
        k += 1
    if k >= len(body) or body[k] != '{':
        return None
    return body[m.end():end - 1], end, k, match_brace(body, k)


def _flat(text):
    return re.sub(r'\s+', ' ', text).strip()


def _line_indent(body, pos):
    return re.match(r'[ \t]*', body[body.rfind('\n', 0, pos) + 1:]).group(0)


def _deeper(block):
    return re.sub(r'\n(?=[^\n])', '\n\t', block)


def _shallower(block):
    return re.sub(r'(?<=\n)\t', '', block)


def mut_logical_if(body, rng):
    """Split or join the two conditions in a braced if.
    Use an else-if chain for || and nested branches without an else for &&."""
    cands = []
    for m in re.finditer(r'(?:\belse\s+)?\bif\s*\(', body):
        info = _braced_if(body, m)
        if not info:
            continue
        cond, end, k, close = info
        block = body[k:close + 1]
        chain = re.compile(r'\s*else\s+if\s*\(').match(body, close + 1)
        has_else = re.compile(r'\s*else\b').match(body, close + 1) is not None
        ors = _split_logical(cond, '||')
        if ors and len(ors) == 2 and not re.search(r'^[ \t]*\w+:[ \t]*$|\bstatic\b', block, re.M):
            cands.append(('split_or', m, end, k, close, ors))
        if chain:
            other = _braced_if(body, chain)
            if other and _flat(body[other[2]:other[3] + 1]) == _flat(block):
                cands.append(('join_or', m, end, k, close, (cond, other[0], other[3])))
        if m.group(0).startswith('else') or has_else:
            continue
        ands = _split_logical(cond, '&&')
        if ands and len(ands) == 2:
            cands.append(('split_and', m, end, k, close, ands))
        inner = body[k + 1:close].strip()
        im = re.match(r'if\s*\(', inner)
        sub = _braced_if(inner, im) if im else None
        if sub and sub[3] == len(inner) - 1:
            cands.append(('join_and', m, end, k, close, (cond, sub[0], inner[sub[1]:])))
    if not cands:
        return None
    # ops holds two conditions. A join also needs the second branch's closing brace
    # index for ||, or the inner block and its leading whitespace for &&.
    kind, m, end, k, close, ops = rng.choice(cands)
    head, gap, block = body[m.start():m.end()], body[end:k], body[k:close + 1]
    stop = close + 1
    if kind == 'split_or':
        new = f'{head}{ops[0]}){gap}{block} else if ({ops[1]}){gap}{block}'
    elif kind == 'split_and':
        indent = _line_indent(body, m.start())
        inner_gap = gap if '\n' not in gap else f'\n{indent}\t'
        new = (f'{head}{ops[0]}){gap}{{\n{indent}\tif ({ops[1]}){inner_gap}{_deeper(block)}\n{indent}}}')
    elif kind == 'join_or':
        new = f'{head}{_wrap(ops[0], "||")} || {_wrap(ops[1], "||")}){gap}{block}'
        stop = ops[2] + 1
    else:
        new = f'{head}{_wrap(ops[0], "&&")} && {_wrap(ops[1], "&&")}){gap}{_shallower(ops[2].strip())}'
    return body[:m.start()] + new + body[stop:]


ARM = r'(?:-?\d\w*|NONE|true|false)'
TERNARY = re.compile(r'^(?P<indent>[ \t]*)(?P<lhs>[A-Za-z_][\w.\->\[\]]*)\s*=(?!=)\s*(?P<cond>[^?;:]+?)\s*\?\s*(?P<a>'
                     + ARM + r')\s*:\s*(?P<b>' + ARM + r')\s*;\s*$')
ARM_STORE = re.compile(r'\s*(?P<open>\{\s*)?(?P<lhs>[A-Za-z_][\w.\->\[\]]*)\s*=(?!=)\s*(?P<v>' + ARM + r')\s*;')


def _value(literal):
    if literal in ('true', 'false'):
        return int(literal == 'true')
    try:
        return -1 if literal == 'NONE' else int(literal.rstrip('uUlL'), 0)
    except ValueError:
        return None


def _arms_ok(a, b):
    """Return True if both literals are recognized and combining them with
    ?: would keep a negative value signed. Treat a U suffix or a value
    above the signed 32-bit maximum as unsigned."""
    va, vb = _value(a), _value(b)
    if va is None or vb is None:
        return False
    wide = any(re.search(r'[uU][lL]*$', x) or v >= 2 ** 31 for x, v in ((a, va), (b, vb)))
    return not (wide and (va < 0 or vb < 0))


def _arm(body, pos):
    """(place, literal, end) of a branch at pos that only stores a literal: 'x = 1;' or '{ x = 1; }'."""
    m = ARM_STORE.match(body, pos)
    if not m:
        return None
    end = m.end()
    if m.group('open'):
        close = re.compile(r'\s*\}').match(body, end)
        if not close:
            return None
        end = close.end()
    return m.group('lhs'), m.group('v'), end


def _if_else_stores(body):
    """(start, end, place, condition, a, b) of each 'if (c) x = A; else x = B;' (braces optional).
    Both values must match ARM and pass _arms_ok as a pair."""
    found = []
    for m in re.finditer(r'\bif\s*\(', body):
        end = _after_paren(body, m.end() - 1)
        first = _arm(body, end) if end else None
        e = re.compile(r'\s*else\b').match(body, first[2]) if first else None
        second = _arm(body, e.end()) if e else None
        if second and second[0] == first[0] and _arms_ok(first[1], second[1]):
            found.append((m.start(), second[2], first[0], body[m.end():end - 1].strip(), first[1], second[1]))
    return found


def mut_ternary(body, rng):
    """Switch between a ternary assignment and an if/else with literal values in both branches."""
    lines = body.split('\n')
    cands = []
    for i, line in enumerate(lines):
        m = TERNARY.match(line)
        if m and not {'?', ',', '='} & {o for o, _ in _top_level(m.group('cond'))} \
                and _arms_ok(m.group('a'), m.group('b')):
            cands.append(('expand', i))
    cands += [('fold', f) for f in _if_else_stores(body)]
    if not cands:
        return None
    kind, where = rng.choice(cands)
    if kind == 'expand':
        m = TERNARY.match(lines[where])
        ind, lhs = m.group('indent'), m.group('lhs')
        lines[where] = (f'{ind}if ({m.group("cond").strip()})\n{ind}\t{lhs} = {m.group("a")};\n'
                        f'{ind}else\n{ind}\t{lhs} = {m.group("b")};')
        return '\n'.join(lines)
    start, end, lhs, cond, a, b = where
    cond = f'({cond})' if {'?', ',', '='} & {o for o, _ in _top_level(cond)} else cond
    return body[:start] + f'{lhs} = {cond} ? {a} : {b};' + body[end:]


TERNARY_ANY = re.compile(r'^(?P<head>[ \t]*(?:return|[A-Za-z_][\w.\->\[\]]*\s*=(?!=)))\s*(?P<cond>[^?;:]+?)\s*\?\s*'
                         r'(?P<a>' + OPERAND + r')\s*:\s*(?P<b>' + OPERAND + r')\s*;\s*$')


def mut_swap_ternary(body, rng):
    """Swap the arms of a ternary expression and negate its condition as in mut_swap_if_else."""
    lines = body.split('\n')
    idx = []
    for i, line in enumerate(lines):
        m = TERNARY_ANY.match(line)
        if m and not {'?', ',', '='} & {o for o, _ in _top_level(m.group('cond'))}:
            idx.append(i)
    if not idx:
        return None
    i = rng.choice(idx)
    m = TERNARY_ANY.match(lines[i])
    lines[i] = f'{m.group("head")} {_negate(m.group("cond"))} ? {m.group("b")} : {m.group("a")};'
    return '\n'.join(lines)


CALLEE = re.compile(r'(?<![\w$])(?!(?:if|while|for|switch|return|sizeof)\b)[A-Za-z_]\w*[ \t]*\(')


def _arg_spans(text, start, end):
    """Return spans split at top-level commas in text[start:end], keeping whitespace."""
    spans, depth, i, arg_start = [], 0, start, start
    while i < end:
        j = skip_comment_or_literal(text, i)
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


def _call_args(text, open_index):
    """Return (argument spans, index after the call) for the '(' at open_index, or None if unclosed.

    Only top-level commas separate arguments. Each text[start:end] keeps
    the surrounding whitespace. An empty argument list still gives one
    span for the text between the parentheses, even when that text is empty.
    """
    end = _after_paren(text, open_index)
    if end is None:
        return None
    return _arg_spans(text, open_index + 1, end - 1), end


def _arg_kind(arg):
    arg = arg.strip()
    if re.fullmatch(r'-?\d\w*|NONE|NULL|true|false', arg):
        return 'literal'
    if arg.startswith('&'):
        return 'address'
    if re.match(r'\([A-Za-z_][\w \t\*]*\)', arg):
        return 'cast'
    return 'value'


def _literal_spans(text):
    """The (start, end) of each comment, string and character literal in text."""
    spans, i = [], 0
    while i < len(text):
        j = skip_comment_or_literal(text, i)
        if j != i:
            spans.append((i, j))
        i = max(j, i + 1)
    return spans


def _in_literal(spans, pos):
    return any(a <= pos < b for a, b in spans)


def _arg_orders(texts):
    """Return (weight, list of original argument indices) for each distinct changed argument list.
    A swap has weight 1, tripled for neighbors and doubled for arguments of the same kind.
    Moving one argument two or more places has weight 1. Keep the first order for each result."""
    n, seen, found = len(texts), {tuple(texts)}, []
    for i in range(n):
        for j in range(i + 1, n):
            order = list(range(n))
            order[i], order[j] = j, i
            weight = (3 if j == i + 1 else 1) * (2 if _arg_kind(texts[i]) == _arg_kind(texts[j]) else 1)
            found.append((weight, order))
    for i in range(n):
        for j in range(n):
            if abs(i - j) >= 2:
                order = [k for k in range(n) if k != i]
                order.insert(j, i)
                found.append((1, order))
    unique = []
    for weight, order in found:
        key = tuple(texts[k] for k in order)
        if key not in seen:
            seen.add(key)
            unique.append((weight, order))
    return unique


def _rearranged(body, spans, texts, order):
    """Return the body with arguments reordered, keeping the whitespace at each position."""
    out = body
    for (a, b), k in reversed(list(zip(spans, order))):   # right to left, so earlier spans keep their place
        lead = len(out[a:b]) - len(out[a:b].lstrip())
        trail = len(out[a:b]) - len(out[a:b].rstrip())
        out = out[:a + lead] + texts[k] + out[b - trail:]
    return out


def _calls(body):
    """Return (spans, stripped arguments) for each call with at least two arguments.

    Skip apparent calls in comments and quoted text.
    """
    calls, literals = [], _literal_spans(body)
    for m in CALLEE.finditer(body):
        if _in_literal(literals, m.start()):
            continue
        got = _call_args(body, m.end() - 1)
        if got and len(got[0]) >= 2:
            calls.append((got[0], [body[a:b].strip() for a, b in got[0]]))
    return calls


def mut_swap_args(body, rng):
    """Swap two arguments of one call or move one argument two or more places.
    A byte match can still pass the wrong values to a callee whose code differs from retail."""
    calls = [(spans, texts, orders) for spans, texts in _calls(body) if (orders := _arg_orders(texts))]
    if not calls:
        return None
    spans, texts, orders = rng.choice(calls)
    order = rng.choices([o for _, o in orders], [w for w, _ in orders])[0]
    return _rearranged(body, spans, texts, order)


SCALARS = r'(?:unsigned long|unsigned short|unsigned char|long|short|char|byte|word|dword|int|real|bool)'
FIELD = r'(?:[A-Za-z_]\w*(?:(?:\.|->)[A-Za-z_]\w*|\[[\w ]+\])+|g_\w+)'     # a field, an element or a global
PLAIN_READ = re.compile(r'^(?P<head>[ \t]*(?P<type>' + SCALARS + r')[ \t]+\w+[ \t]*=[ \t]*)(?P<field>' + FIELD
                        + r')[ \t]*;[ \t]*$')
VOLATILE_READ = re.compile(r'^(?P<head>[ \t]*(?P<type>' + SCALARS + r')[ \t]+\w+[ \t]*=[ \t]*)'
                           r'\*\((?:const )?volatile (?P=type) \*\)&(?P<field>' + FIELD + r')[ \t]*;[ \t]*$')
LITERAL_STORE = re.compile(r'^(?P<indent>[ \t]*)(?P<place>' + FIELD + r')[ \t]*=[ \t]*'
                           r'(?P<value>-?\d\w*|NONE|true|false)[ \t]*;[ \t]*$')
VOLATILE_STORE = re.compile(r'^(?P<indent>[ \t]*)\*\(volatile \w+ \*\)&(?P<place>' + FIELD + r')[ \t]*=[ \t]*'
                            r'(?P<value>[^;]+);[ \t]*$')


def mut_volatile_access(body, rng):
    """Add or remove a volatile cast on a read or store of a field, array element or global.
    A read uses the receiving local's type. A new store uses bool for true or false.
    Otherwise it draws a type with relative weights of 3 for long, 1 for short and 1 for byte.
    The chosen type can differ in width from the destination."""
    lines = body.split('\n')
    cands = [(i, 'wrap') for i, l in enumerate(lines) if PLAIN_READ.match(l)]
    cands += [(i, 'plain') for i, l in enumerate(lines) if VOLATILE_READ.match(l)]
    cands += [(i, 'store') for i, l in enumerate(lines) if LITERAL_STORE.match(l)]
    cands += [(i, 'unstore') for i, l in enumerate(lines) if VOLATILE_STORE.match(l)]
    if not cands:
        return None
    i, kind = rng.choice(cands)
    if kind == 'wrap':
        m = PLAIN_READ.match(lines[i])
        lines[i] = f'{m.group("head")}*(volatile {m.group("type")} *)&{m.group("field")};'
    elif kind == 'plain':
        m = VOLATILE_READ.match(lines[i])
        lines[i] = f'{m.group("head")}{m.group("field")};'
    elif kind == 'store':
        m = LITERAL_STORE.match(lines[i])
        store_type = ('bool' if m.group('value') in ('true', 'false')
                      else rng.choice(['long', 'long', 'long', 'short', 'byte']))
        lines[i] = f'{m.group("indent")}*(volatile {store_type} *)&{m.group("place")} = {m.group("value")};'
    else:
        m = VOLATILE_STORE.match(lines[i])
        lines[i] = f'{m.group("indent")}{m.group("place")} = {m.group("value")};'
    return '\n'.join(lines)


POINTER_LOCAL = re.compile(r'^(?P<indent>[ \t]*)(?P<type>(?:const )?[A-Za-z_]\w*)(?P<volatile> volatile)?'
                           r'(?P<const> const)?[ \t]*\*[ \t]*(?P<name>\w+)[ \t]*=[ \t]*(?P<rest>[^;]+;[ \t]*)$')


def mut_volatile_pointer(body, rng):
    """Toggle volatile on the type a local pointer points to.

    With 'T volatile *p', each read through p accesses memory.
    """
    lines = body.split('\n')
    cands = []
    for i, l in enumerate(lines):
        m = POINTER_LOCAL.match(l)
        if m and m.group('type') not in ('return', 'else', 'case', 'goto', 'delete'):
            cands.append(i)
    if not cands:
        return None
    i = rng.choice(cands)
    m = POINTER_LOCAL.match(lines[i])
    volatile = '' if m.group('volatile') else ' volatile'
    lines[i] = (f'{m.group("indent")}{m.group("type")}{volatile}{m.group("const") or ""} *{m.group("name")} = '
                f'{m.group("rest")}')
    return '\n'.join(lines)


# Sharing a constant such as NONE, 0 or 1.0f can change when the compiler loads
# it into a register. That placement is often the last difference in a near miss.
LITERAL = re.compile(r'(?<![A-Za-z0-9_.])(?:NONE|true|false|0x[0-9A-Fa-f]+|'
                     r'\d+(?:\.\d*)?(?:[eE][-+]?\d+)?[fF]?)(?![A-Za-z0-9_.])')


def _code_only(text):
    """Blank out comments and quoted literals while preserving offsets and newlines."""
    out = list(text)
    for i, j in _literal_spans(text):
        for k in range(i, j):
            if out[k] != '\n':
                out[k] = ' '
    return ''.join(out)


def _literal_type(literal):
    if literal == 'NONE':
        return 'long'
    if literal in ('true', 'false'):
        return 'bool'
    if literal.startswith('0x'):
        return 'dword'
    if re.search(r'[.eEfF]', literal):
        return 'real'
    return 'long'


def _repeated_literals(body, code):
    """Find literals with 2 to 16 eligible uses in code, the result of _code_only(body).
    Return (literal, uses) pairs. Each use gives its start, exclusive end, line start
    and original line from body."""
    found = {}
    for m in LITERAL.finditer(code):
        literal = m.group(0)
        start, end = m.start(), m.end()
        line_start = code.rfind('\n', 0, start) + 1
        line_end = code.find('\n', end)
        line_end = len(code) if line_end < 0 else line_end
        line = body[line_start:line_end]
        before = line[:start - line_start]
        if re.match(r'[ \t]*(?:case\b|default\b|#|static\b|typedef\b|enum\b)', line):
            continue
        if '__asm' in line or 'sizeof' in before:
            continue
        if '[' in before and re.search(r'\b(?:char|byte|short|long|int|dword|word|real|float|double|bool|void|'
                                       r'[sc]_\w+)\s+\w+\s*\[', line):
            continue                    # skip possible array bounds on declaration lines
        found.setdefault(literal, []).append((start, end, line_start, line))
    return [(literal, uses) for literal, uses in found.items() if 2 <= len(uses) <= 16]


def mut_shared_constant(body, rng):
    """Replace all eligible uses of one repeated literal with a new local.
    Declare it at the top of the body or just before the first use if the
    indentation and braces suggest that all uses share that scope."""
    code = _code_only(body)
    choices = _repeated_literals(body, code)
    if not choices:
        return None
    literal, uses = rng.choice(choices)
    name = _fresh_temp(body)
    type_ = _literal_type(literal)
    _, _, first_line_start, first_line = uses[0]
    first_indent = first_line[:len(first_line) - len(first_line.lstrip())]
    min_indent = min(len(line) - len(line.lstrip()) for _, _, _, line in uses)
    depth = code[:first_line_start].count('{') - code[:first_line_start].count('}')

    def stays_in_scope(start):
        """Check whether the first use's block stays open through the use at start."""
        d = depth
        for ch in code[first_line_start:start]:
            if ch == '{':
                d += 1
            elif ch == '}':
                d -= 1
            if d < depth:
                return False
        return True

    before_first = (len(first_indent) == min_indent
                    and not re.match(r'[ \t]*(?:else|case|default)\b', first_line)
                    and all(stays_in_scope(start) for start, _, _, _ in uses[1:]))
    # A line indented with a form feed can have a use but no matching top line.
    top = re.search(r'(?m)^(?P<ind>[ \t]*)\S', body)
    places = []
    if before_first or top is None:
        places.append((first_line_start, first_indent))
    if top and (not before_first or top.start() != first_line_start):
        places.append((top.start(), top.group('ind')))
    at, indent = rng.choice(places)
    edits = [(start, end, name) for start, end, _, _ in uses]
    edits.append((at, at, f'{indent}{type_} {name} = {literal};\n'))
    for start, end, replacement in sorted(edits, reverse=True):
        body = body[:start] + replacement + body[end:]
    return body


MUTATIONS = [mut_swap_operands, mut_reorder, mut_retype, mut_introduce_temp, mut_inline_temp, mut_swap_if_else,
             mut_for_while, mut_compound, mut_increment, mut_split_decl, mut_chain_assign, mut_bool_flag,
             mut_logical_if, mut_ternary, mut_swap_ternary, mut_swap_args,
             mut_volatile_access, mut_volatile_pointer, mut_shared_constant]


# Relative weights for typed_mutations.mutate. Unlisted mutations have weight 1.
WEIGHTS = {mut_swap_args: 6, mut_reorder: 2, mut_swap_operands: 2, mut_shared_constant: 3}
