"""Classes each change to a decompiled function by the rules of
docs/MATCHING_WITH_LANES.md ("Real source or a score steer?"), to help an
author or a reviewer read a diff that lowers a score: is it source a person
would write, a form kept only inside a byte match, or a form never kept?

It compares two versions of each changed source in src/: by default the
working tree against HEAD (--base names another commit, such as
upstream/main; the comparison is then with the point this branch started
from, git merge-base, so what the base changed since is not counted), or two
files (--old and --new). Inside each function marked
"// @retail 0x..." whose text changed, it splits the change into hunks (lines
compared without indentation or comments) and classes each:

  content: fine in a change that does not match, when it lowers the score by
  8 or more
    helper       an existing helper, accessor or macro is called where the old
                 text spelled its work out
    type         only type words changed: a declared width or signedness (still
                 needs evidence that it is the field's or parameter's type)
    control      a loop or selection kind changed with the same work (for and
                 while, if and ?:, an early return and an else), or a hunk that
                 is part of one such restructure
    include      an #include added outside the functions, for a helper
  control: check the listing: real source only when retail makes the test
    guard        a new if that brings no new call: an early return, or a store
                 (or call) skipped under a test the old text did not make.
                 Picked by score it is a steer; it is content only when
                 retail's listing has the test
  match only: kept only in a change that makes the function match retail
    order        the same tokens in another order: statement, operand or
                 declaration order
    moved        lines moved, unchanged
    declaration  a declaration split from or merged with its first assignment,
                 or a bare declaration added, dropped or moved
    spelling     only an increment or compound-assignment spelling, or how a
                 test against zero is spelled (!x, x == 0, x <= 0), changed
    cast         only casts or parentheses changed
    inlined local
                 a local removed and its value written where it was read
    written out  a helper call replaced by its body written out
    one-use local, reference local, flag local
                 a new local read once, a new reference local, or a new bool
                 that carries a test's result
    re-lookup    a lookup (a *_get function or *_GET macro) called more often
                 than before
    mixed helper a helper used at one site while the same operation stays
                 spelled out at another
    volatile     a volatile access on a parameter, a local or data reached
                 through a pointer: docs/DECOMPILING.md allows it only with a
                 comment saying why (comments are not read here: check it)
    other        anything else: read it (also a hunk outside any function)
  banned: never kept
    banned       volatile on a global (or on what cannot be told from one),
                 noinline, #pragma, __assume, a (void) read, a dead store (a
                 value written and written again before any read), an unused
                 local, or identical arms (if and else, or ?:)

Each function gets the verdict of its worst hunk, best first: content,
control: check the listing, match only, banned; a last line counts the
functions of each. The classes come from the text alone and cover only the
patterns above: a first pass, which does not replace reading the listing or
the review. Exit status 0 when every changed function is content, 1 otherwise
(a guard too, until the listing shows retail's test).

    python tools/steer_lint.py [--base REV] [src/<file>.cpp ...]
    python tools/steer_lint.py --old OLD.cpp --new NEW.cpp [--address 0x...]
"""
import argparse
import difflib
import os
import re
import subprocess
import sys
from collections import Counter

from reduced import find_body, match_brace
from xbe import ROOT

TOKEN = re.compile(r'0x[0-9a-fA-F]+[uUlL]*|\d+\.\d*(?:e[+-]?\d+)?f?|\d+[uUlLf]*|[A-Za-z_]\w*|->|\+\+|--|<<=|>>='
                   r'|<<|>>|[-+*/%&|^!=<>]=|&&|\|\||::|\S')
TYPE_WORDS = {'long', 'short', 'char', 'int', 'dword', 'word', 'byte', 'real', 'bool', 'unsigned', 'signed', 'float',
              'double', 'qword', 'const', 'long_flags', 'word_flags', 'byte_flags', 'datum_index'}
KEYWORDS = {'if', 'else', 'for', 'while', 'do', 'switch', 'case', 'return', 'break', 'continue', 'sizeof', 'default',
            'goto'}
CONTROL_TOKENS = {'for', 'while', 'do', 'if', 'else', 'switch', 'case', '?', ':'}
RESTRUCTURE_TOKENS = {'!', 'return', ';', 'else', '{', '}', '(', ')', 'if', 'while', 'for', 'do', 'break',
                      'continue', '&&', '||', '<', '>', '<=', '>=', '==', '!='}  # a test negated with its branches
LOOKUP = re.compile(r'\b([A-Z][A-Z0-9_]*_GET|[a-z_0-9]*_get|DATUM_GET)\b')
BANNED = re.compile(r'noinline|#\s*pragma|__assume|\(void\)\s*[A-Za-z_(*]')
VOLATILE = re.compile(r'\bvolatile\b')
# a cast to a volatile type and what it applies to: (T volatile *)&root->..., (T volatile *)root(...)
VOLATILE_CAST = re.compile(r'\(\s*[^()]*\bvolatile\b[^()]*\)\s*(&?)\s*\(?\s*([A-Za-z_]\w*)'
                           r'((?:\s*(?:->|\.|\[[^\]]*\]|\()\s*\w*)*)')
# the name a declaration with volatile in it declares: volatile long x, long *volatile p, T volatile &r = ...
VOLATILE_DECLARATION = re.compile(r'\bvolatile\b[\s\w:*&]*?\b([A-Za-z_]\w*)\s*(?:=|;|,|\)|\[)')
LOCAL = re.compile(r'^\s*(?:(?:const|volatile|register|unsigned|signed|struct|class|union|enum)\s+)*'
                   r'([A-Za-z_][\w:]*)(?:\s+(?:const|volatile)\b)?(?:\s*\*+\s*(?:(?:const|volatile)\s+)*|\s*&\s*|\s+)'
                   r'([A-Za-z_]\w*)\s*(?:=|;|\[|,)')
FOR_LOCAL = re.compile(r'\bfor\s*\(\s*(?:const\s+)?[A-Za-z_][\w:]*\s*\**\s*([A-Za-z_]\w*)\s*=')
CALL = re.compile(r'\b([A-Za-z_]\w*)\s*\(')
BARE_DECLARATION = re.compile(r'^\s*(?:const\s+)?[A-Za-z_]\w*\s*[*&]?\s*[A-Za-z_]\w*\s*;\s*$')
NEW_LOCAL = re.compile(r'^\s*(?:const\s+)?([A-Za-z_][\w:]*)(?:\s*(\*+|&)\s*|\s+)(?:const\s+)?([A-Za-z_]\w*)\s*(=|;|\[)')
ZERO_TEST_TOKENS = {'!', '<=', '==', '!=', '>', '<', '>=', '0'}
MARKER = re.compile(r'^[ \t]*//[ \t]*@retail[ \t]+(0x[0-9a-fA-F]+)\b[^\n]*$', re.M)
CONTENT = ('helper', 'type', 'control', 'include')
GUARD_FREE = {'?', 'switch', 'case', '&&', '||', 'while', 'for', 'do', 'else', 'if', 'goto'}  # a test or jump made an if
CHECK = ('guard',)  # real source only when retail's listing has the test
VERDICTS = ('content', 'control: check the listing', 'match only', 'banned')  # best first


def tokens(line):
    return TOKEN.findall(re.sub(r'//.*', '', line))


def normal(line):
    """A line as its tokens: indentation, spacing and comments do not count."""
    return ' '.join(tokens(line))


def functions(text):
    """{address: (start, end)} of each function marked // @retail in text:
    from its marker to its closing brace."""
    out = {}
    for m in MARKER.finditer(text):
        va = int(m.group(1), 16)
        try:
            start, _ = find_body(text, va)
        except ValueError:
            continue
        if va not in out:
            out[va] = (m.start(), match_brace(text, start - 1) + 1)
    return out


def known_calls(text, root=ROOT):
    """The names text and the headers in root's include/ call: the helpers,
    accessors and macros that already exist."""
    names = set(CALL.findall(text))
    folder = os.path.join(root, 'include')
    for name in sorted(os.listdir(folder)) if os.path.isdir(folder) else ():
        if name.endswith('.h'):
            with open(os.path.join(folder, name), encoding='utf-8', errors='replace') as f:
                names |= set(CALL.findall(f.read()))
    return names


def _calls(text):
    return Counter(c for c in CALL.findall(text) if c not in KEYWORDS)


def _plain_names(lines):
    """The names in lines that are not members (after -> or .), once per use."""
    ts = [t for line in lines for t in tokens(line)]
    return [t for k, t in enumerate(ts) if (k == 0 or ts[k - 1] not in ('->', '.')) and re.match(r'[A-Za-z_]', t)]


def _plain_uses(name, lines):
    return _plain_names(lines).count(name)


def _ifs(ts):
    """How many if statements tokens ts hold (#if is not one)."""
    return sum(t == 'if' and (k == 0 or ts[k - 1] != '#') for k, t in enumerate(ts))


def declared_names(body):
    """The parameters and locals of the function whose text (marker to closing
    brace) is body (lines); a static local is not one (it is a global)."""
    text = '\n'.join(body)
    head, brace, rest = text.partition('{')
    names = set()
    open_ = head.find('(')
    if open_ >= 0:
        params = head[open_ + 1:head.rfind(')')]
        depth, part = 0, ''
        for ch in params + ',':
            depth += (ch in '(<') - (ch in ')>')
            if ch == ',' and depth == 0:
                words = re.findall(r'[A-Za-z_]\w*', re.sub(r'\[[^\]]*\]|=.*', '', part, flags=re.S))
                if words and words[-1] not in TYPE_WORDS | {'void', 'volatile'}:
                    names.add(words[-1])
                part = ''
            else:
                part += ch
    for line in rest.split('\n') if brace else ():
        m = LOCAL.match(line)
        if m and m.group(1) not in KEYWORDS | {'return', 'delete', 'goto', 'new', 'throw', 'static', 'extern'}:
            names.add(m.group(2))
        names |= set(FOR_LOCAL.findall(line))
    return names


def volatile_target(line, names):
    """(where, name) for a new volatile on line, in a function whose parameters
    and locals are names: where is 'pointer' (data reached through a
    pointer), 'local' (a parameter or local), or 'global' (a global, a static
    or what cannot be told from a global)."""
    if re.match(r'^\s*(?:static|extern)\b', line):
        m = VOLATILE_DECLARATION.search(line)
        return 'global', m.group(1) if m else line.strip()
    m = VOLATILE_CAST.search(line)
    if m:
        amp, root, rest = m.groups()
        if '->' in rest or rest.lstrip().startswith('('):
            return 'pointer', root  # root->field, or what a call returns
        if root in names:
            return ('local' if amp and '[' not in rest else 'pointer'), root
        return 'global', root
    m = VOLATILE_DECLARATION.search(line)
    if m and re.search(r'\bvolatile\b[\s\w:]*\*', line):
        return 'pointer', m.group(1)  # a pointer to volatile data
    if m:
        return 'local', m.group(1)  # declared here: a parameter or a local
    return 'global', line.strip()


def classify(old, new, old_body, new_body, known, moved):
    """(class, why) of one hunk: old lines replaced by new lines, inside a
    function whose whole old and new bodies are old_body and new_body (lines).
    moved holds the normal() lines both deleted and added somewhere."""
    old_tokens = [t for line in old for t in tokens(line)]
    new_tokens = [t for line in new for t in tokens(line)]
    old_text, new_text = ' '.join(old), ' '.join(new)
    if BANNED.search(new_text) and not BANNED.search(old_text):
        return 'banned', BANNED.search(new_text).group(0).strip()
    fresh = [line for line in new if VOLATILE.search(line) and normal(line) not in moved
             and normal(line) not in {normal(x) for x in old}]
    if fresh and len(VOLATILE.findall(new_text)) > len(VOLATILE.findall(old_text)):
        names = declared_names(new_body)
        targets = [volatile_target(line, names) for line in fresh]
        for where, name in targets:
            if where == 'global':
                return 'banned', f'volatile on {name}, not a parameter, a local or data reached through a pointer'
        where, name = targets[0]
        return 'volatile', (f'volatile on {"data reached through " if where == "pointer" else ""}{name}: '
                            'needs a comment saying why')
    for m in re.finditer(r'\?\s*([^:;?]+?)\s*:\s*([^;?]+?)\s*[;)]', new_text):
        if m.group(1).strip() == m.group(2).strip() and m.group(0) not in old_text:
            return 'banned', 'identical arms of ?:'
    lines = [normal(line) for line in old + new if normal(line)]
    if lines and all(line in moved for line in lines):
        return 'moved', 'lines moved unchanged'
    if old_tokens and sorted(old_tokens) == sorted(new_tokens):
        return 'order', 'the same tokens in another order'
    plain_old = [t for t in old_tokens if t not in TYPE_WORDS]
    plain_new = [t for t in new_tokens if t not in TYPE_WORDS]
    if plain_old and plain_old == plain_new:
        return 'type', 'type words only: {} -> {}'.format(' '.join(t for t in old_tokens if t in TYPE_WORDS),
                                                         ' '.join(t for t in new_tokens if t in TYPE_WORDS))
    if all(BARE_DECLARATION.match(line) or not line.strip() for line in old + new):
        return 'declaration', 'a bare declaration added, dropped or moved'
    plain_old = [t for t in old_tokens if t not in TYPE_WORDS]
    plain_new = [t for t in new_tokens if t not in TYPE_WORDS]
    if len(old) == len(new) == 1 and plain_old == plain_new and abs(len(old_tokens) - len(new_tokens)) == 1:
        longer = old[0] if len(old_tokens) > len(new_tokens) else new[0]
        if re.match(r'^\s*(?:const\s+)?[A-Za-z_]\w*\s+[A-Za-z_]\w*\s*=', longer):
            return 'declaration', 'a declaration split from or merged with its assignment'

    def spelled(ts):
        text = re.sub(r'(?:^|(?<=; ))((?:\w+ (?:-> |\. ))*\w+) = \1 ([-+*/&|^]|<<|>>) ', r'\1 \2= ', ' '.join(ts))
        text = text.replace('+= 1', '++').replace('-= 1', '--')
        return re.sub(r'(\w+) \+\+|\+\+ (\w+)', r'INC_\1\2', re.sub(r'(\w+) --|-- (\w+)', r'DEC_\1\2', text))
    if spelled(old_tokens) == spelled(new_tokens):
        return 'spelling', 'increment or compound-assignment spelling'
    changed = (Counter(old_tokens) - Counter(new_tokens)) + (Counter(new_tokens) - Counter(old_tokens))
    if changed and set(changed) <= ZERO_TEST_TOKENS and '!' in changed:
        return 'spelling', 'a test against zero spelled another way'
    old_calls, new_calls = _calls(old_text), _calls(new_text)
    gone, added = old_calls - new_calls, new_calls - old_calls
    for name in {m for line in new_body for m in LOOKUP.findall(line)} & set(added):
        before = sum(len(re.findall(r'\b%s\b' % name, line)) for line in old_body)
        if before and sum(len(re.findall(r'\b%s\b' % name, line)) for line in new_body) > before:
            return 're-lookup', f'{name} called more often'
    if gone and not added and len(new_tokens) > len(old_tokens):
        return 'written out', 'call to ' + ', '.join(sorted(gone)) + ' written out'
    if [t for t in plain_old if t not in '()*'] == [t for t in plain_new if t not in '()*']:
        return 'cast', 'casts or parentheses only'

    def control(ts):
        return sorted(t for t in ts if t in CONTROL_TOKENS)
    # a new if, with no else, taking the place of no other test (a switch, ?:, && or || turned into ifs is
    # control), in a function that has one if more than before (not one moved from another hunk)
    removed = Counter(old_tokens) - Counter(new_tokens)
    if _ifs(new_tokens) > _ifs(old_tokens) and new_tokens.count('else') <= old_tokens.count('else') \
            and not set(removed) & GUARD_FREE and not added \
            and _ifs([t for x in new_body for t in tokens(x)]) > _ifs([t for x in old_body for t in tokens(x)]):
        tail = new_tokens[len(new_tokens) - new_tokens[::-1].index('if'):]
        what = 'an early return' if 'return' in tail else 'what it controls skipped when the test fails'
        return 'guard', f'a new if with no new call ({what}): real only if retail makes the test'
    if control(old_tokens) != control(new_tokens) and not added and not gone:
        return 'control', 'control kind {} -> {}'.format(' '.join(control(old_tokens)) or '-',
                                                         ' '.join(control(new_tokens)) or '-')
    old_names = set(_plain_names(old_body))
    for line in new:
        m = NEW_LOCAL.match(line)
        if not m or m.group(1) in KEYWORDS or m.group(1) in ('return', 'delete', 'goto') or m.group(3) in old_names:
            continue
        name = m.group(3)
        if _plain_uses(name, new_body) <= 1:
            return 'banned', f'unused local {name}'
        if m.group(1) == 'bool' and re.search(r'\bif\s*\(\s*!?\s*%s\s*\)' % name, '\n'.join(new_body)):
            return 'flag local', f'flag local {name}'
        if m.group(2) == '&':
            return 'reference local', f'reference local {name}'
        if _plain_uses(name, new_body) - 1 <= 1:
            return 'one-use local', f'one-use local {name}'
    if added:
        unknown = sorted(c for c in added if c not in known)
        if unknown:
            return 'other', 'calls what the tree does not have: ' + ', '.join(unknown)
        spelled_out = [normal(line) for line in old if normal(line) and normal(line) in map(normal, new_body)]
        if spelled_out:
            return 'mixed helper', (', '.join(sorted(added)) + ' here, the same operation still spelled out: '
                                    + spelled_out[0])
        return 'helper', 'existing ' + ', '.join(sorted(added)) + (
            ' in place of ' + ', '.join(sorted(gone)) if gone else '')
    return 'other', ''


def hunks(a, b):
    """(i1, i2, j1, j2) of each change from lines a to lines b, compared by normal()."""
    matcher = difflib.SequenceMatcher(None, [normal(x) for x in a], [normal(x) for x in b], autojunk=False)
    return [(i1, i2, j1, j2) for tag, i1, i2, j1, j2 in matcher.get_opcodes() if tag != 'equal']


def _block_end(lines, i):
    """The index of the line that closes the block whose '{' is on line i, or None."""
    depth = 0
    for k in range(i, len(lines)):
        depth += normal(lines[k]).count('{') - normal(lines[k]).count('}')
        if depth == 0:
            return k
    return None


def _banned_spans(old_body, new_body):
    """[(first, end, why)] of the line spans of new_body that hold a banned
    form old_body does not: a dead store (a plain store to a local followed,
    at the same indent, by another store to it that does not read it), and
    if and else arms that are the same."""
    old_lines = {normal(line) for line in old_body}
    out = []
    for i, line in enumerate(new_body):
        m = re.match(r'^\s*(?:[A-Za-z_][\w:]*(?:\s*\*+\s*|\s+))?([A-Za-z_]\w*)\s*=(?!=)', line)
        nxt = next((k for k in range(i + 1, len(new_body)) if normal(new_body[k])), None)
        if m and nxt is not None and not {normal(line), normal(new_body[nxt])} <= old_lines:
            name = m.group(1)
            again = re.match(r'^\s*%s\s*=(?!=)(.*)$' % re.escape(name), new_body[nxt])
            if (again and _indent(new_body[nxt]) == _indent(line) and name not in _plain_names([again.group(1)])
                    and not re.search(r'[\[(]', line.split('=', 1)[0])):
                out.append((i, nxt + 1, f'dead store to {name}'))
        if re.match(r'^\s*if\s*\(', line) and i + 1 < len(new_body) and normal(new_body[i + 1]) == '{':
            e1 = _block_end(new_body, i + 1)
            if e1 and e1 + 2 < len(new_body) and normal(new_body[e1 + 1]) == 'else' and normal(new_body[e1 + 2]) == '{':
                e2 = _block_end(new_body, e1 + 2)
                arm = [normal(x) for x in new_body[i + 2:e1]]
                if e2 and arm == [normal(x) for x in new_body[e1 + 3:e2]] and \
                        not all(normal(x) in old_lines for x in new_body[i:e2 + 1]):
                    out.append((i, e2 + 1, 'identical if and else arms'))
    return out


def _indent(line):
    return line[:len(line) - len(line.lstrip())]


def lint_function(old_body, new_body, known):
    """[(class, why, old lines, new lines)] of each hunk between two versions
    of one function (lists of lines)."""
    found = hunks(old_body, new_body)
    deleted = [normal(line) for i1, i2, _, _ in found for line in old_body[i1:i2] if normal(line)]
    added = [normal(line) for _, _, j1, j2 in found for line in new_body[j1:j2] if normal(line)]
    moved = set(deleted) & set(added)
    out = [[*classify(old_body[i1:i2], new_body[j1:j2], old_body, new_body, known, moved),
            old_body[i1:i2], new_body[j1:j2]] for i1, i2, j1, j2 in found]
    # a local removed and its value written where it was read: its declaration and every rewritten use
    new_words = {t for line in new_body for t in tokens(line)}
    for line in old_body:
        m = NEW_LOCAL.match(line)
        if not m or m.group(4) != '=' or m.group(3) in new_words or m.group(1) in KEYWORDS:
            continue
        name, value = m.group(3), line.split('=', 1)[1].strip().rstrip(';').strip()
        for hunk in out:
            if hunk[0] in CONTENT or hunk[0] in ('banned', 'volatile'):
                continue
            olds = [normal(x) for x in hunk[2] if normal(x)]
            news = [normal(x) for x in hunk[3] if normal(x)]
            if olds == [normal(line)] and not news:
                hunk[0], hunk[1] = 'inlined local', f'{name} removed, {value} written where it was read'
            elif news and [normal(re.sub(r'\b%s\b' % re.escape(name), value, x)) for x in hunk[2] if normal(x)] == news:
                hunk[0], hunk[1] = 'inlined local', f'{value} read in place of {name}'
    # one control restructure spread over several hunks: what all of them remove and add differs only by control
    removed = Counter(t for i1, i2, _, _ in found for line in old_body[i1:i2] for t in tokens(line))
    put = Counter(t for _, _, j1, j2 in found for line in new_body[j1:j2] for t in tokens(line))
    left = (removed - put) + (put - removed)
    if left and set(left) <= RESTRUCTURE_TOKENS and set(left) & {'{', '}', 'else', 'return', 'if', 'while', 'for',
                                                                  'do', 'break', 'continue'}:
        net = ' '.join(f'{t}x{n}' for t, n in sorted(left.items()))
        same_calls = _calls('\n'.join(old_body)) == _calls('\n'.join(new_body))
        for hunk in out:
            if hunk[0] not in CONTENT and hunk[0] not in ('order', 'banned', 'volatile') or \
                    hunk[0] == 'helper' and same_calls:
                hunk[0], hunk[1] = 'control', f'part of one control restructure (net tokens {net})'
    # the braces of a new if's block, apart from its head: part of the guard
    if any(hunk[0] == 'guard' for hunk in out):
        for hunk in out:
            if hunk[0] == 'other' and {normal(x) for x in hunk[2] + hunk[3]} <= {'{', '}', ''}:
                hunk[0], hunk[1] = 'guard', 'the braces of a new if'
    # last: a banned form stays banned whatever else the hunk is
    for j1, j2, why in _banned_spans(old_body, new_body):
        for hunk, (_, _, k1, k2) in zip(out, found):
            if k1 < j2 and j1 < max(k2, k1 + 1):
                hunk[0], hunk[1] = 'banned', why
    return [tuple(h) for h in out]


def _uncommented(text):
    """text with its comments blanked (lines kept), so that they never read as code; the markers stay."""
    def blank(m):
        s = m.group(0)
        if s.startswith('"') or s.startswith("'") or MARKER.match(s):
            return s
        return re.sub(r'[^\n]', ' ', s) if s.startswith('/*') else ''
    return re.sub(r'"(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])*\'|/\*.*?\*/|[ \t]*//[^\n]*', blank, text, flags=re.S)


def lint_text(old, new, root=ROOT, addresses=None):
    """{address: [(class, why, old lines, new lines)]} for each function marked
    in new whose text differs from old's (all of them when old lacks it), and
    under None the hunks outside every function. addresses, if given, limits
    the functions."""
    old, new = _uncommented(old), _uncommented(new)
    old_functions, new_functions = functions(old), functions(new)
    known = known_calls(old, root)
    out = {}
    for va, (start, end) in sorted(new_functions.items()):
        if addresses and va not in addresses:
            continue
        before = old[slice(*old_functions[va])] if va in old_functions else ''
        after = new[start:end]
        if before != after:
            out[va] = lint_function(before.split('\n') if before else [], after.split('\n'), known)
    if not addresses:
        outside = []
        for text, spans in ((old, old_functions), (new, new_functions)):
            kept, at = [], 0
            for start, end in sorted(spans.values()):
                kept.append(text[at:start])
                at = end
            outside.append(''.join(kept + [text[at:]]).split('\n'))
        rest = [(outside[0][i1:i2], outside[1][j1:j2]) for i1, i2, j1, j2 in hunks(*outside)]
        rest = [(o, n) for o, n in rest if any(x.strip() for x in o + n)]  # comments are blanked: not code
        if rest:
            if all(not o and all(not x.strip() or x.lstrip().startswith('#include') for x in n) for o, n in rest):
                out[None] = [('include', 'an #include added', [], [x for _, n in rest for x in n])]
            else:
                out[None] = [('banned', 'volatile outside the functions: a global or a type', o, n)
                             if len(VOLATILE.findall(' '.join(n))) > len(VOLATILE.findall(' '.join(o)))
                             else ('other', 'outside the functions: read it', o, n) for o, n in rest]
    return out


def kind(cls):
    """The verdict one hunk's class gives: one of VERDICTS."""
    return ('content' if cls in CONTENT else 'control: check the listing' if cls in CHECK
            else 'banned' if cls == 'banned' else 'match only')


def verdict(hunks_):
    """The verdict of a function's hunks: that of the worst (VERDICTS, best first)."""
    return max((kind(c) for c, *_ in hunks_), key=VERDICTS.index, default='content')


def report(path, results, out=print, counts=None):
    """Prints results (lint_text's) for the source at path; True when all is
    content. counts (a Counter), if given, counts each function's verdict."""
    clean = True
    for va, found in results.items():
        word = verdict(found)
        clean &= word == 'content'
        if counts is not None:
            counts[word] += 1
        where = 'outside the functions' if va is None else f'{va:#x}'
        out(f'{path} {where}: {word} ({len(found)} hunk{"" if len(found) == 1 else "s"})')
        for cls, why, old, new in found:
            out(f'  {kind(cls)}: {cls}' + (f': {why}' if why else ''))
            for sign, lines in (('-', old), ('+', new)):
                for line in lines:
                    if line.strip():
                        out(f'    {sign} {line.strip()}')
    return clean


def summary(counts):
    """The last line: how many changed functions got each verdict."""
    return ', '.join(f'{counts[v]} {v}' for v in VERDICTS) + ' (changed functions; exit 0 only when all are content)'


def _git(*args):
    return subprocess.run(['git', *args], cwd=ROOT, capture_output=True, text=True, encoding='utf-8',
                          errors='replace', check=True).stdout


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument('paths', nargs='*', help='sources to compare (default: every changed src/*.cpp)')
    ap.add_argument('--base', default='HEAD', help='compare the working tree with the point HEAD left this commit '
                    '(git merge-base REV HEAD; default HEAD)')
    ap.add_argument('--old', help='compare this file ...')
    ap.add_argument('--new', help='... with this one, instead of git')
    ap.add_argument('--address', action='append', default=[], metavar='VA', help='only this function (repeatable)')
    args = ap.parse_args()
    addresses = {int(a, 16) for a in args.address} or None
    clean, counts = True, Counter()
    if args.old or args.new:
        if not (args.old and args.new) or args.paths:
            ap.error('--old and --new go together, without paths')
        texts = []
        for path in (args.old, args.new):
            with open(path, encoding='utf-8', errors='replace') as f:
                texts.append(f.read())
        clean = report(args.new, lint_text(*texts, addresses=addresses), counts=counts)
    else:
        # the point where this branch left the base: what the base changed since is not the branch's change
        try:
            base = _git('merge-base', args.base, 'HEAD').strip()
        except subprocess.CalledProcessError:
            ap.error(f'no common ancestor of {args.base} and HEAD')
        paths = args.paths or [os.path.join(ROOT, p) for p in _git('diff', '--name-only', base, '--', 'src').split()
                               if p.endswith('.cpp')]
        for path in paths:
            rel = os.path.relpath(os.path.abspath(path), ROOT).replace(os.sep, '/')
            try:
                old = _git('show', f'{base}:{rel}')
            except subprocess.CalledProcessError:
                old = ''
            with open(os.path.join(ROOT, rel), encoding='utf-8', errors='replace') as f:
                clean &= report(rel, lint_text(old, f.read(), addresses=addresses), counts=counts)
    print(summary(counts))
    sys.exit(0 if clean else 1)


if __name__ == '__main__':
    main()
