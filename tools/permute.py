"""Source permuter: rewrites the body of a function marked "// @retail 0x<va>"
many ways, rebuilds, and keeps the variant with the fewest differing
instructions (0 = MATCH).

It works on a copy of src/, include/ and config/ (and the build caches
build/obj and build/gen) in a scratch build root under build/permute/, so
the repository is never modified unless --write or --write-only-match is
given, and then only with a strictly better variant of the one function.
The scratch builds compile stale sources in parallel (HALO2_BUILD_JOBS, or
the CPU count, at most 16) and keep their last image when nothing it was
linked from changed.
--write writes the best variant whenever it scores better than the original;
it may behave differently from the original. --write-only-match writes it only
when a full build finds that it matches retail exactly and every decompiled
function it calls matches too: then its bytes, and the registers its calls
use, are retail's. (A function that calls code which does not match yet can
match retail's bytes with two arguments swapped, say, since under LTCG a call
follows its callee's registers; such a match is reported, not written.) That
is the option for unattended runs.

--fast scores each variant on a reduced image instead of the whole program
(tools/build.py's build(units=...)): the function's own source, and the
sources that define its callees in retail, their callees in turn, and so on
through every decompiled callee (--depth N stops after N levels). The search
starts with a full build of the original, which adds what pins calling
conventions there: the sources that take the address of the function or of a
function it calls, the stubs that call one, and the library objects the full
image takes. The reduced image is linked with those, the ballast, and
unresolved externals allowed. A try recompiles only the function's source and
links a small part of the program. A variant that scores
better on the reduced image is scored again by a full build, and becomes the
best only if that build agrees it is better, so the best variant, the only
one --write writes, always has a full-build score. Both scores are printed.
Without --tries, --time-limit alone bounds a fast search, from the end of that
first build. --jobs N runs N fast scorers at once on one search, each in its
own scratch root with its own seed (S, S + 1, ...). A fast search links its
images, reduced and full, as .img files in build/permute/<va>/, one folder per
scratch root, never as .exe (antivirus software flags the reduced ones), and
removes them when it ends.

The default search is greedy: the walk moves to a variant that scores no
worse, and the search ends when the walk's position has no new variants. Its
mutations (MUTATIONS) are drawn by WEIGHTS.
--anneal (with --fast) searches by simulated annealing instead, and adds the
typed mutations (TYPED_MUTATIONS, weight 1). The walk also takes a worse
variant, with a probability that falls over the run: a typically worse one
(the median of those seen) one time in ten at first, one in two hundred at
the end (see Anneal). It restarts from the best, or from the original, after 30
tries without a new best, or when its position has no new variants left. It
applies one mutation at a time, sometimes two to four. It ends at the time
or try limit, or when restarts find nothing new. Only a variant better than
the best on the reduced image costs a full build, as before. The typed
mutations read the types the function's source and headers declare. They
cover the order of independent statements, a call argument held in a local,
a field cached in a local or read again, x != 0 against x, early returns, a
volatile local, integer width and signedness, casts, and do/while. No
variant is scored twice.
--batch K (with --fast) adds the batch sieve: each worker proposes K variants
at a time, builds them as renamed copies of the function in one compile of its
source and one link with the reduced image's other objects, and keys each
copy's code. Most variants compile to code an earlier one already had; those
take that variant's score with no build, and only variants with new code are
scored on the reduced image (see BatchSieve). A share of the repeats (--audit,
5% by default) is scored anyway, and one that scores differently from its
code's first variant is printed as a hidden change.
--check-mutations compiles a few single-mutation variants of the function for
every mutation, as batch copies, and prints how many of each do not compile:
a mutation that often writes text that does not compile wastes builds, and
its failures point at a bug in it. It searches nothing.

    python tools/permute.py <va> [--tries N] [--seed S] [--time-limit SECONDS]
                            [--write | --write-only-match]
                            [--fast [--jobs N] [--depth N] [--anneal] [--batch K [--audit SHARE]]]
    python tools/permute.py <va> --check-mutations [--batch K] [--seed S]
"""
import argparse
import bisect
import dataclasses
import difflib
import functools
import hashlib
import json
import os
import random
import re
import secrets
import shutil
import sys
import threading
import time
from collections import Counter
from concurrent.futures import ThreadPoolExecutor
from dataclasses import dataclass
from functools import cached_property

import build
import build_lock
import check
from inventory import read_rows
from linkmap import LinkMap
from pe import Pe
from reduced import (Image, _skip_literal, fields_within, find_body, library_symbols, match_brace, pinning_units,
                     reduced_units, rel_target)
from xbe import FUNCTIONS_CSV, ROOT, Xbe, retail_xbe_path, xdk_dir

WORST = 10 ** 6
DEFAULT_TRIES = 200
BUILD_JOBS = max(1, int(os.environ.get('HALO2_BUILD_JOBS') or min(16, os.cpu_count() or 1)))
# ^ sources the scratch builds compile at once, as tools/check.py does
INT_TYPES = ['long', 'int', 'short', 'unsigned long', 'dword']
CHAR_TYPES = ['char', 'byte']
NOT_NAMES = {'long', 'int', 'short', 'unsigned', 'char', 'byte', 'dword', 'word', 'const', 'void', 'static', 'sizeof',
             'float', 'real', 'double', 'struct', 'return'}
STATEMENT_STOP = ('for', 'while', 'if', 'else', 'do', 'return', 'break', 'continue', 'goto', 'switch', 'case')


# ----------------------------------------------------------------- mutations

OPERAND = (r'(?:\([A-Za-z_][\w \t\*]*\))?~?(?:\([^()\n]*\)|[A-Za-z_]\w*(?:(?:\.|->)[A-Za-z_]\w*)*(?:\[[^\]\n]*\])?'
           r'|\d\w*)')
COMMUTATIVE = ['+', '*', '&', '|', '^', '==', '!=']
FLIPPED = {'<': '>', '>': '<', '<=': '>=', '>=': '<='}
BINARY = re.compile(r'(?P<a>' + OPERAND + r')\s*(?P<op><=|>=|==|!=|[-+*&|^<>])\s*(?P<b>'
                    + OPERAND + r')(?=\s*[;,)])')
GUARD_BEFORE = re.compile(r'(?:^|[(=,;{\n]|\breturn)[ \t]*$')


def binary_spans(text):
    """Matches of a lone 'A op B' with simple operands, delimited so that the
    whole text between the delimiters is the expression."""
    spans = []
    for m in BINARY.finditer(text):
        if GUARD_BEFORE.search(text[:m.start('a')]):
            spans.append(m)
    return spans


def mut_swap_operands(body, rng):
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
    """(start, end) of balanced parenthesized groups that look like arithmetic."""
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
    lines = body.split('\n')
    cands = []
    for i, line in enumerate(lines):
        s = line.strip()
        if not _is_simple_statement(line) and not s.startswith('return'):
            continue
        if not s.endswith(';') or s.startswith('//'):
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
    lines = body.split('\n')
    cands = []
    for i, line in enumerate(lines):
        m = TEMP_DECL.match(line)
        if not m or m.group('type').split()[0] in ('return',):
            continue
        name, expr = m.group('name'), m.group('expr').strip()
        uses = [j for j, l in enumerate(lines) if j != i and re.search(r'\b%s\b' % name, l)]
        if len(uses) != 1 or uses[0] < i or len(re.findall(r'\b%s\b', body)) > 99:
            continue
        j = uses[0]
        if len(re.findall(r'\b%s\b' % name, body)) != 2 or re.search(r'\b%s\b\s*(?:[-+*&|^]?=[^=]|\+\+|--)' % name, lines[j]):
            continue
        # nothing between the two lines may touch what expr reads
        deps = _names(expr)
        if any(deps & _names(l) for l in lines[i + 1:j]) or any(_has_call(l) for l in lines[i + 1:j]):
            continue
        if re.search(r'\b%s\b' % name, lines[j].split('//')[0]) is None or lines[j].lstrip().startswith(('for', 'while')):
            continue
        cands.append((i, j, name, expr))
    if not cands:
        return None
    i, j, name, expr = rng.choice(cands)
    simple = re.fullmatch(r'[\w.\->]+|\([^()]*\)', expr) is not None
    lines[j] = re.sub(r'\b%s\b' % name, (expr if simple else f'({expr})').replace('\\', '\\\\'), lines[j])
    del lines[i]
    return '\n'.join(lines)


def _split_top(text, start):
    """Index just after the balanced '(...)' that starts at start."""
    depth = 0
    for i in range(start, len(text)):
        if text[i] == '(':
            depth += 1
        elif text[i] == ')':
            depth -= 1
            if depth == 0:
                return i + 1
    return None


def _negate(cond):
    cond = cond.strip()
    m = re.fullmatch(r'(?P<a>[^<>=!&|()]+?)\s*(?P<op>==|!=|<=|>=|<|>)\s*(?P<b>[^<>=!&|()]+)', cond)
    if m:
        inverse = {'==': '!=', '!=': '==', '<': '>=', '>': '<=', '<=': '>', '>=': '<'}[m.group('op')]
        return f"{m.group('a')} {inverse} {m.group('b')}"
    m = re.fullmatch(r'!\s*(\w+)', cond)
    if m:
        return m.group(1)
    m = re.fullmatch(r'!\s*\((.*)\)', cond)
    if m and _split_top(cond, cond.index('(')) == len(cond):
        return m.group(1)
    return f'!({cond})'


def mut_swap_if_else(body, rng):
    cands = []
    for m in re.finditer(r'\bif\s*\(', body):
        end = _split_top(body, m.end() - 1)
        if end is None:
            continue
        k = end
        while k < len(body) and body[k] in ' \t\r\n':
            k += 1
        if k >= len(body) or body[k] != '{':
            continue
        close = match_brace(body, k)
        e = re.compile(r'\s*else\s*\{').match(body, close + 1)
        if not e:
            continue
        eopen = e.end() - 1
        cands.append((m, end, k, close, eopen, match_brace(body, eopen)))
    if not cands:
        return None
    m, end, k, close, eopen, eclose = rng.choice(cands)
    cond = body[m.end():end - 1]
    then, other = body[k + 1:close], body[eopen + 1:eclose]
    gap = body[end:k]
    mid = body[close + 1:eopen]
    return (body[:m.end()] + _negate(cond) + ')' + gap + '{' + other + '}' + mid + '{' + then + '}'
            + body[eclose + 1:])


FOR = re.compile(r'^(?P<indent>[ \t]*)for\s*\((?P<init>[^;{}]*);(?P<cond>[^;{}]*);(?P<inc>[^;{}]*)\)\s*\{\s*$')


def mut_for_while(body, rng):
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
    lines = body.split('\n')
    cands = []
    for i, line in enumerate(lines):
        for kind, pat in (('expand', COMPOUND), ('fold', EXPANDED)):
            m = pat.match(line)
            if m and '(' not in m.group('lhs') and '++' not in line and '--' not in line:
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
        if rhs.startswith('(') and rhs.endswith(')') and _split_top(rhs, 0) == len(rhs):
            rhs = rhs[1:-1]
        lines[i] = f'{ind}{lhs} {op}= {rhs};'
    return '\n'.join(lines)


STEP = re.compile(r'(?:(?<=^)|(?<=;)|(?<=\n))(?P<pre>[ \t]*)(?:(?P<a>\+\+|--)(?P<n1>[A-Za-z_]\w*)|(?P<n2>[A-Za-z_]\w*)(?P<b>\+\+|--))(?=[ \t]*[;)])')
FOR_STEP = re.compile(r'(?<=;)(?P<pre>[ \t]*)(?:(?P<a>\+\+|--)(?P<n1>[A-Za-z_]\w*)|(?P<n2>[A-Za-z_]\w*)(?P<b>\+\+|--))(?=[ \t]*\))')


def mut_increment(body, rng):
    spans = list(STEP.finditer(body)) + list(FOR_STEP.finditer(body))
    plus_one = list(re.finditer(r'(?m)^(?P<pre>[ \t]*)(?P<n>[A-Za-z_]\w*)\s*(?P<s>[-+])=\s*1;', body))
    if not spans and not plus_one:
        return None
    if plus_one and (not spans or rng.random() < 0.3):
        m = rng.choice(plus_one)
        return body[:m.start()] + f'{m.group("pre")}{m.group("n")}{m.group("s")}{m.group("s")};' + body[m.end():]
    m = rng.choice(spans)
    if m.group('a'):
        new = f'{m.group("pre")}{m.group("n1")}{m.group("a")}'
    else:
        new = f'{m.group("pre")}{m.group("b")}{m.group("n2")}'
    return body[:m.start()] + new + body[m.end():]


DECL_INIT = re.compile(r'^(?P<indent>[ \t]*)(?P<type>unsigned long|long|int|short|dword|char|byte|[\w ]+\*)[ \t]*(?P<name>\w+)\s*=\s*(?P<expr>[^;]+);\s*$')
DECL_ONLY = re.compile(r'^(?P<indent>[ \t]*)(?P<type>unsigned long|long|int|short|dword|char|byte|[\w ]+\*)[ \t]*(?P<name>\w+);\s*$')


def mut_split_decl(body, rng):
    """'T x = e;' <-> 'T x;' followed by 'x = e;'."""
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


# Idiom mutations: the same behaviour spelled the way the original source may have spelled it.

LOOSER = {'&&': {'||', '?', ',', '='}, '||': {'?', ',', '='}}   # operators that bind more loosely than the key


def _top_level(text):
    """The operators of text outside brackets, strings and comments that matter for precedence:
    '&&', '||', '?', ',' and assignments (plain or compound), as (operator, index) pairs."""
    found, depth, i = [], 0, 0
    while i < len(text):
        j = _skip_literal(text, i)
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
    """The operands of a top-level 'a op b op c' (op is '&&' or '||'), else None: also None
    when cond has a looser operator at the top level (a conditional, an assignment, a comma)."""
    ops = _top_level(cond)
    if any(o in LOOSER[op] for o, _ in ops):
        return None
    cuts = [i for o, i in ops if o == op]
    if not cuts:
        return None
    parts = [cond[a:b].strip() for a, b in zip([0] + [i + 2 for i in cuts], cuts + [len(cond)])]
    return parts if all(parts) else None


def _wrap(text, op):
    """text as an operand of op, in parentheses when it holds a looser operator."""
    return f'({text})' if any(o in LOOSER[op] for o, _ in _top_level(text)) else text


def _plain_literal(text):
    """True for a literal that every scalar type, bool included, holds unchanged."""
    return text in ('0', '1', 'true', 'false')


PLACE = r'[A-Za-z_]\w*(?:(?:\.|->)[A-Za-z_]\w*|\[\w+\])?'


def _independent(x, y):
    """True when storing to the place x cannot change where the place y is, nor the reverse."""
    if not (re.fullmatch(PLACE, x) and re.fullmatch(PLACE, y)):
        return False
    return not any(re.fullmatch(r'[A-Za-z_]\w*', p) and p in _names(q) for p, q in ((x, y), (y, x)))


def _starts_statement(lines, i, labels=True):
    """True when line i begins a statement, not the one-statement body of an if, else, for or while;
    a label before it counts as a start only with labels=True (a declaration cannot follow one)."""
    before = next((l.strip() for l in reversed(lines[:i]) if l.strip() and not l.strip().startswith('//')), ';')
    if before.endswith(':') and labels:
        return re.fullmatch(r'(?:case\b[^:]*|default|\w+)\s*:', before) is not None
    return before.endswith((';', '{', '}'))


CHAIN = re.compile(r'^(?P<indent>[ \t]*)(?P<a>[A-Za-z_][\w.\->\[\]]*)\s*=\s*(?P<b>[A-Za-z_][\w.\->\[\]]*)\s*=\s*'
                   r'(?P<v>\w+)\s*;\s*$')
PLAIN = re.compile(r'^(?P<indent>[ \t]*)(?P<a>[A-Za-z_][\w.\->\[\]]*)\s*=\s*(?P<v>\w+)\s*;\s*$')


def mut_chain_assign(body, rng):
    """'a = b = 0;' <-> 'b = 0; a = 0;': the chain stores to b first, the pair in either order.
    Only 0, 1, true and false, so that a bool or narrow b cannot change what a receives."""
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
    """(indent, condition, rest of the line) of a line that starts with 'if (', else None."""
    m = re.match(r'^([ \t]*)if\s*\(', line)
    end = _split_top(line, m.end() - 1) if m else None
    return (m.group(1), line[m.end():end - 1], line[end:]) if end else None


def mut_bool_flag(body, rng):
    """'if (a && b) S' <-> 'bool flag0 = false; if (a) flag0 = b; if (flag0) S': a named bool gets a home."""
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
    """For the match m of 'if (': (condition, end of the condition, index of '{', index of '}'), else None."""
    end = _split_top(body, m.end() - 1)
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


def mut_or_split(body, rng):
    """'if (a || b) {S}' <-> 'if (a) {S} else if (b) {S}' and
    'if (a && b) {S}' (without an else) <-> 'if (a) { if (b) {S} }'."""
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
        if sub and sub[3] == len(inner) - 1 and not re.compile(r'\s*else\b').match(inner, sub[3] + 1):
            cands.append(('join_and', m, end, k, close, (cond, sub[0], inner[sub[1]:])))
    if not cands:
        return None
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
    """Both arms are literals that give a ?: the same value as each store: a negative next to an
    unsigned or 32-bit-wide literal would put them in unsigned arithmetic."""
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
    """(start, end, place, condition, a, b) of each 'if (c) x = A; else x = B;' (braces optional)."""
    found = []
    for m in re.finditer(r'\bif\s*\(', body):
        end = _split_top(body, m.end() - 1)
        first = _arm(body, end) if end else None
        e = re.compile(r'\s*else\b').match(body, first[2]) if first else None
        second = _arm(body, e.end()) if e else None
        if second and second[0] == first[0] and _arms_ok(first[1], second[1]):
            found.append((m.start(), second[2], first[0], body[m.end():end - 1].strip(), first[1], second[1]))
    return found


def mut_ternary(body, rng):
    """'x = c ? 1 : 0;' <-> 'if (c) x = 1; else x = 0;' (literal arms only)."""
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
    """'c ? a : b' -> '!c ? b : a' (the condition negated the way mut_swap_if_else negates one)."""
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


# What the edits that turned near functions into matches did (the last change to the body, from the history of
# config/functions.csv): in the largest group two arguments of a call traded places; next came volatile reads and
# qualifiers, then locals that take the address of a field or hoist a loop's declaration.

CALLEE = re.compile(r'(?<![\w$])(?!(?:if|while|for|switch|return|sizeof)\b)[A-Za-z_]\w*[ \t]*\(')


def _call_args(text, open_index):
    """([(start, end) of each argument], index after the call) for the call whose '(' is at open_index."""
    end = _split_top(text, open_index)
    if end is None:
        return None
    spans, depth, start, i = [], 0, open_index + 1, open_index + 1
    while i < end - 1:
        j = _skip_literal(text, i)
        if j != i:
            i = j
            continue
        if text[i] in '([{':
            depth += 1
        elif text[i] in ')]}':
            depth -= 1
        elif text[i] == ',' and depth == 0:
            spans.append((start, i))
            start = i + 1
        i += 1
    spans.append((start, end - 1))
    return spans, end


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
        j = _skip_literal(text, i)
        if j != i:
            spans.append((i, j))
        i = max(j, i + 1)
    return spans


def _arg_orders(texts):
    """[(weight, order)] for each way to rearrange a call's arguments: a swap of two (neighbours and arguments of the
    same kind are likelier) or one argument moved two or more places, which also covers a rotation of three."""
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
    """body with the arguments at spans replaced by texts[k] for k in order (spacing around each kept)."""
    out = body
    for (a, b), k in reversed(list(zip(spans, order))):   # right to left, so earlier spans keep their place
        lead = len(out[a:b]) - len(out[a:b].lstrip())
        trail = len(out[a:b]) - len(out[a:b].rstrip())
        out = out[:a + lead] + texts[k] + out[b - trail:]
    return out


def _calls(body):
    """[(spans, texts)] for each call in body with two or more arguments, outside comments and strings."""
    calls, literals = [], _literal_spans(body)
    for m in CALLEE.finditer(body):
        if any(a <= m.start() < b for a, b in literals):
            continue
        got = _call_args(body, m.end() - 1)
        if got and len(got[0]) >= 2:
            calls.append((got[0], [body[a:b].strip() for a, b in got[0]]))
    return calls


def mut_swap_args(body, rng):
    """f(a, b, c) -> f(b, a, c) or f(b, c, a): two arguments of one call trade places, or one moves two or more
    places. What the call means changes, so a variant is kept only when its code gets closer to retail."""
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


def mut_volatile_read(body, rng):
    """'T x = p->f;' <-> 'T x = *(volatile T *)&p->f;' (a global too), and
    'p->f = 0;' <-> '*(volatile T *)&p->f = 0;': the access goes to memory, at T's width."""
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
        width = ('bool' if m.group('value') in ('true', 'false')
                 else rng.choice(['long', 'long', 'long', 'short', 'byte']))
        lines[i] = f'{m.group("indent")}*(volatile {width} *)&{m.group("place")} = {m.group("value")};'
    else:
        m = VOLATILE_STORE.match(lines[i])
        lines[i] = f'{m.group("indent")}{m.group("place")} = {m.group("value")};'
    return '\n'.join(lines)


POINTER_LOCAL = re.compile(r'^(?P<indent>[ \t]*)(?P<type>(?:const )?[A-Za-z_]\w*)(?P<volatile> volatile)?'
                           r'(?P<const> const)?[ \t]*\*[ \t]*(?P<name>\w+)[ \t]*=[ \t]*(?P<rest>[^;]+;[ \t]*)$')


def mut_volatile_pointer(body, rng):
    """'T *p = e;' <-> 'T volatile *p = e;': every read through p goes to memory."""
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


# A repeated literal or constant, held in one named local. The scheduler places
# the load of a shared constant (NONE, 0, 1.0f, ...) differently from the
# repeated immediate stores, and that placement is often the last difference in
# a near miss. Insert the declaration at the top of the body or immediately
# before the first use in code (not in a comment, string, case label, array
# bound or static initializer).
LITERAL = re.compile(r'(?<![A-Za-z0-9_.])(?:NONE|true|false|0x[0-9A-Fa-f]+|'
                     r'\d+(?:\.\d*)?(?:[eE][-+]?\d+)?[fF]?)(?![A-Za-z0-9_.])')


def _code_only(text):
    """text with comments and string/character literals blanked out, its length
    and newlines kept, so a literal found in it is code at the same offset."""
    out, i = list(text), 0
    while i < len(text):
        j = _skip_literal(text, i)
        if j == i:
            i += 1
            continue
        for k in range(i, j):
            if out[k] != '\n':
                out[k] = ' '
        i = j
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


def mut_shared_constant(body, rng):
    """Turns a literal repeated in code into one local, declared before its
    first use or at the top of the body, and replaces the other uses with that
    local. This changes when the constant reaches a register, which is what
    some near misses need; the literals in comments, strings, case labels,
    array bounds and static initializers are left alone."""
    code = _code_only(body)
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
            continue                    # an array bound, not a value
        found.setdefault(literal, []).append((start, end, line_start, line))
    choices = [(literal, uses) for literal, uses in found.items() if 2 <= len(uses) <= 16]
    if not choices:
        return None
    literal, uses = rng.choice(choices)
    name = _fresh_temp(body)
    type_ = _literal_type(literal)
    first_start, _, first_line_start, first_line = uses[0]
    first_indent = first_line[:len(first_line) - len(first_line.lstrip())]
    min_indent = min(len(line) - len(line.lstrip()) for _, _, _, line in uses)
    depth = code[:first_line_start].count('{') - code[:first_line_start].count('}')

    def stays_in_scope(start):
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
    places = []
    if before_first:
        places.append((first_line_start, first_indent))
    m = re.search(r'(?m)^(?P<ind>[ \t]*)\S', body)
    if m and (not before_first or m.start() != first_line_start):
        places.append((m.start(), m.group('ind')))
    if not places:
        places.append((first_line_start, first_indent))
    at, indent = rng.choice(places)
    edits = [(start, end, name) for start, end, _, _ in uses]
    edits.append((at, at, f'{indent}{type_} {name} = {literal};\n'))
    for start, end, replacement in sorted(edits, reverse=True):
        body = body[:start] + replacement + body[end:]
    return body


MUTATIONS = [mut_swap_operands, mut_reorder, mut_retype, mut_introduce_temp, mut_inline_temp, mut_swap_if_else,
             mut_for_while, mut_compound, mut_increment, mut_split_decl, mut_chain_assign, mut_bool_flag,
             mut_or_split, mut_ternary, mut_swap_ternary, mut_swap_args,
             mut_volatile_read, mut_volatile_pointer, mut_shared_constant]


# Tried more often: call arguments traded places in a fifth of the edits that made a near function match, and
# statement order or operand order in a few more (see the comment above mut_swap_args). The rest weigh 1.
WEIGHTS = {mut_swap_args: 6, mut_reorder: 2, mut_swap_operands: 2, mut_shared_constant: 3}


# ------------------------------------------------- typed mutations (--anneal)
#
# The rewrites below aim at what tells a near miss from a match under LTCG,
# besides the ones above: statement order, a value held in a local or read
# again, a local's width and signedness, comparisons with zero, early
# returns, a volatile local, loop rotation. Most
# need types (to declare a local), so they take a Context besides the body:
# the function's parameters and return type, and the text of its source file
# and the headers it includes, where structures, globals and callees are
# declared. Each returns None when it has nothing to rewrite.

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
OPERATORS = ['<<=', '>>=', '->', '&&', '||', '==', '!=', '<=', '>=', '<<', '>>', '+=', '-=', '*=', '/=', '%=', '&=',
             '|=', '^=', '++', '--', '::', '?', ':', '=', '<', '>', '+', '-', '*', '/', '%', '&', '|', '^', ',', '!',
             '~', '.']
LVALUE = r'[A-Za-z_]\w*(?:\s*(?:\.|->)\s*[A-Za-z_]\w*|\s*\[[^\[\]\n]*\])*'
ASSIGNMENT = re.compile(r'^\s*(?P<lhs>' + LVALUE + r')\s*(?P<op><<|>>|[-+*/%&|^])?=(?!=)(?P<rhs>.*);\s*$')
MEMBER_CHAIN = re.compile(r'(?<![\w.])(?<!->)(?P<chain>[A-Za-z_]\w*(?:\s*(?:->|\.)\s*[A-Za-z_]\w*)+)(?!\s*(?:\(|\[|->|\.|\w))')
# integer types by (width, signedness); bool stands apart
WIDTHS = {'char': (1, 's'), 'signed char': (1, 's'), 'byte': (1, 'u'), 'unsigned char': (1, 'u'), 'bool': (1, 'b'),
          'short': (2, 's'), 'word': (2, 'u'), 'unsigned short': (2, 'u'), 'long': (4, 's'), 'int': (4, 's'),
          'dword': (4, 'u'), 'unsigned long': (4, 'u'), 'unsigned int': (4, 'u'), 'unsigned': (4, 'u')}
WIDTH_NAMES = {(1, 's'): 'char', (1, 'u'): 'byte', (2, 's'): 'short', (2, 'u'): 'word', (4, 's'): 'long',
               (4, 'u'): 'dword'}
INT_NAMES = '|'.join(sorted(WIDTHS, key=len, reverse=True))
INT_DECL = re.compile(r'^(?P<indent>[ \t]*)(?P<pre>(?:(?:const|volatile|static)\s+)*)(?P<type>' + INT_NAMES +
                      r')(?P<rest>[ \t]+[A-Za-z_]\w*\s*[;=,].*)$')  # not an array, which goes to pointers
CAST = re.compile(r'(?<![\w)\]])\(\s*(?P<type>' + INT_NAMES + r')\s*(?P<ptr>\**)\s*\)')


class Context:
    """What the typed mutations know beyond the body: the function's parameter
    list and return type, text (its source file and the headers that file
    includes) to look up structure fields, globals and callees in, and own
    (the source file alone; text when not given), and start (where the
    function's body starts in own, when known)."""

    def __init__(self, params='', returns='', text='', own=None, start=None):
        self.params, self.returns, self.text = params, returns, text
        self.own = text if own is None else own
        self.start = start
        self._cache = {}

    def _find(self, key, pattern, accept=lambda m: True):
        if key not in self._cache:
            self._cache[key] = next((m for m in re.finditer(pattern, self.text, re.M) if accept(m)), None)
        return self._cache[key]

    def global_type(self, name):
        """The declared type of a global variable, or None."""
        m = self._find(('global', name), r'^[ \t]*(?:(?:extern|static)[ \t]+)*' + VARIABLE.pattern.replace(
            r'(?P<name>[A-Za-z_]\w*)', re.escape(name)), _declares)
        return _var_type(m) if m else None

    def function_type(self, name):
        """The return type of a function declared or defined in the text, or None."""
        m = self._find(('function', name), r'^[ \t]*(?:(?:extern|static|inline|virtual)[ \t]+)*(?P<type>' + TYPE
                       + r')(?P<ptr>' + POINTERS + r')\s*(?:__\w+\s+)?\b' + re.escape(name) + r'\s*\(', _declares)
        return _var_type(m) if m else None

    def field_type(self, struct, field, depth=0):
        """The type of a structure's field (looked up in its bases too), or None."""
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
            if not f:  # one of a list ('real i, j, k;', also in an anonymous struct), pointers left out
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
    """The Context of the function whose body starts at start in text, the
    source of a file under root."""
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
    """A type's text without qualifiers that do not change it here: 'long', 's_item *'."""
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
    """The type a match of TYPE and POINTERS (and an optional array) declares."""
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
    """Whether text takes the address of the variable name (&name, not a && b)."""
    return re.search(r'(?<!&)&\s*%s\b' % re.escape(name), text) is not None


def _parens(expr):
    """expr, in parentheses unless it is a single operand."""
    return f'({expr})' if _operators(expr) else expr


def _zero_compared(expr):
    """(x, '==' or '!=') when expr is x == 0 or x != 0, else None."""
    ops = _operators(expr)
    if len(ops) == 1 and ops[0][1] in ('==', '!=') and expr[ops[0][0] + 2:].strip() == '0':
        return expr[:ops[0][0]].strip(), ops[0][1]
    return None


def declared_types(body, context=None):
    """name -> type of the function's parameters and of the locals the body declares."""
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
    spans, depth, i, s = [], 0, start, start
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
            spans.append((s, i))
            s = i + 1
        i += 1
    spans.append((s, end))
    return spans


def _is_cast(inner):
    """Whether the text between a pair of parentheses reads as a type (a cast) with no context at hand."""
    inner = inner.strip()
    if not re.fullmatch(TYPE + POINTERS, inner):
        return False
    words = inner.replace('*', ' ').split()
    return '*' in inner or words[-1] in SCALAR_WORDS


def _operators(text):
    """(index, operator) of the binary and ternary operators at nesting depth 0
    of an expression (a '(' that reads as a cast makes the next operator unary)."""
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
    """The type of an expression, as far as declarations tell it, or None."""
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
    return sum(len(l) + 1 for l in lines[:i]) + len(_indent(lines[i]))


def _opens_statement(lines, i):
    """Whether a declaration can go before line i: the line begins a statement,
    or it is the whole body of a control statement (_insert_before braces
    both then)."""
    return _starts_statement(lines, i) or _controlled('\n'.join(lines), _line_start(lines, i))


def _needs_braces(lines, i):
    """Whether a declaration put before line i needs braces around the two: line
    i is the whole body of a control statement, or follows a label, which a
    declaration cannot, or is a statement (not a declaration) right in a
    switch, where a later case label would skip the declaration's
    initialization."""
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
    """(variables written, memory written (lvalue texts), names read, makes a call) of a simple statement."""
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
    """Whether two simple statements can run in either order: neither writes a
    variable the other reads or writes, nor memory (an lvalue) the other names,
    and they do not both make calls."""
    wa, ma, ra, ca = _effects(a)
    wb, mb, rb, cb = _effects(b)
    if (ca and cb) or wa & (wb | rb) or wb & (wa | ra):
        return False
    flat_a, flat_b = _squash(a), _squash(b)
    return not any(x in flat_b for x in ma) and not any(x in flat_a for x in mb)


def mut_reorder_fields(body, rng, context=None):
    """Swaps two adjacent statements that share a name, which mut_reorder
    leaves alone, when they are independent all the same: stores to two
    fields through one pointer, or two locals set from one value."""
    lines = body.split('\n')
    pairs = []
    for i in range(len(lines) - 1):
        a, b = lines[i], lines[i + 1]
        if not (_is_simple_statement(a) and _is_simple_statement(b)) or _indent(a) != _indent(b):
            continue
        if not (_names(a) & _names(b)) and not (_has_call(a) and _has_call(b)):
            continue  # mut_reorder's
        if _reorderable(a, b) and not _controlled(body, _line_start(lines, i)):
            pairs.append(i)
    if not pairs:
        return None
    i = rng.choice(pairs)
    lines[i], lines[i + 1] = lines[i + 1], lines[i]
    return '\n'.join(lines)


def mut_move_statement(body, rng, context=None):
    """Moves one statement two or more places up or down a run of simple
    statements at one indent, past only statements it is independent of
    (_reorderable): the order of a block of stores, which the adjacent swaps
    of mut_reorder and mut_reorder_fields reach only in several steps."""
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
    """(open, close) indices of the parentheses of each call's argument list in text."""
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
    return re.search(r'\b%s\b\s*(?:(?:<<|>>|[-+*/%%&|^])?=(?!=)|\+\+|--)|(?:\+\+|--)\s*%s\b|(?<!&)&\s*%s\b'
                     % (name, name, name), line) is not None


def mut_inline_local(body, rng, context=None):
    """Replaces a local used once by the expression it is set to, for the
    types mut_inline_temp leaves alone (short, bool, char, real, ...); a cast
    keeps the local's type when the expression's differs."""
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
    """Reads p->field (or a longer chain) into a new local before its first
    read, and reads the local instead to the end of that block, or until the
    field or p is written."""
    lines = body.split('\n')
    types = declared_types(body, context)
    found = {}  # chain -> (the line of its first read, its type)
    for i, line in enumerate(lines):
        s = line.strip()
        if s.startswith(('//', '#', 'else', '}', 'case', 'default')) or not s:
            continue
        d = DECLARATION.match(line)
        whole = _squash(line[d.end():]).lstrip('=').rstrip(';') if d and _is_declaration(d) else None
        for key, _, _ in _chain_reads(line):
            if key not in found and key != whole:  # caching all of a local's value only renames it
                found[key] = i, expr_type(key, types, context)
    braced = {i: _needs_braces(lines, i) for i, _ in found.values()}  # then the local lives in line i only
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
    """Replaces a local set from p->field and read more than once by p->field
    itself at each read (mut_inline_temp and mut_inline_local take the locals
    read once)."""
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
    """Whether an expression is a comparison, a negation or a logical and/or."""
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
    sets = [m.span('rhs') for m in re.finditer(r'(?m)^[ \t]*(?P<lhs>(?:bool\s+)?' + LVALUE
                                               + r')\s*=(?!=)\s*(?P<rhs>[^;]+?)\s*;', body)
            if m.group('lhs').startswith('bool') or expr_type(m.group('lhs'), types, context) == 'bool']
    if context is not None and context.returns == 'bool':
        sets += [m.span('rhs') for m in re.finditer(r'\breturn\s+(?P<rhs>[^;]+?)\s*;', body)]
    for s, e in sets:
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



def _brace_map(body):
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


def _reaches_return(body, i, name, pairs):
    """Whether control at i, between statements, goes straight to 'return
    name;': through ends of blocks (past an if's else), labels, gotos and a
    switch's break, and nothing else."""
    for _ in range(64):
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
    """In a function that ends 'return r;' with r a local: 'r = x;' from where
    control goes straight to that return -> 'return x;' (dropping a goto that
    follows), and back: 'if (c) { ...; return x; }' followed by the rest of
    its block -> 'if (c) { ...; r = x; } else { the rest }'."""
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
    """For mut_early_return: (start, end, text) that turns the return r, the
    last statement of 'if (c) { ...; return x; } rest' (rest: the rest of the
    block), into 'if (c) { ...; name = x; } else { rest }'; None when that
    does not keep the meaning."""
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
    """Makes a local itself volatile, which keeps it in memory: 'volatile long
    x', 's *volatile p'; or takes that away. (mut_volatile_pointer makes what
    a pointer points to volatile, mut_volatile_read one access.)"""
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
    """Integer types one step from t: the other signedness, or the next width."""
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
    """The first step to one exit, which mut_early_return cannot take: in a
    function that returns a value from more than one place and ends 'return
    x;' (x not a local), declare 'T result;' (T the function's return type)
    and end 'result = x; return result;'. mut_early_return then turns the
    earlier returns into stores to result one at a time. Not when that last
    return is the unbraced body of a control statement."""
    returns = (context.returns if context else '').strip()
    if not returns or returns == 'void' or '&' in returns:
        return None
    exits = list(re.finditer(r'\breturn\s+(?P<x>[^;]+);', body))
    last = ([None] + list(re.finditer(r'(?m)^(?P<ind>[ \t]*)return\s+(?P<x>[^;]+);[ \t]*$', body)))[-1]
    if len(exits) < 2 or not last or body[last.end():].strip() or exits[-1].start() != last.start() + len(last.group('ind')):
        return None
    declared = {m.group('name') for m in DECLARATION.finditer(body) if _is_declaration(m)}
    if last.group('x').strip() in declared or _controlled(body, last.start() + len(last.group('ind'))):
        return None                     # the last return the whole body of an unbraced while/if: two statements there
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


STATIC_HELPER = re.compile(r'^[ \t]*(?:static|PRIVATE)[ \t]+(?:(?:__forceinline|inline)[ \t]+)?(?P<ret>(?:const[ \t]+)?[A-Za-z_]\w*'
                           r'(?:[ \t]*\*)*)[ \t]*\b(?P<name>[A-Za-z_]\w*)[ \t]*\((?P<params>[^()]*)\)\s*\{\s*'
                           r'return\s+(?P<expr>[^;{}]+);\s*\}', re.M)
SIMPLE_ARG = re.compile(r'^\s*(?:[A-Za-z_]\w*|-?\d[\w.]*)\s*$')


def _helper_params(params):
    """The (type, name) pairs of a helper's parameter list, or None when a
    parameter cannot be named or its type cannot be written as a cast (a
    reference, an array, a function pointer, a default or '...')."""
    out = []
    for p in [p.strip() for p in params.split(',')] if params.strip() not in ('', 'void') else []:
        m = re.search(r'([A-Za-z_]\w*)\s*$', p)
        if not m or m.group(1) in NOT_NAMES or p == m.group(1) or re.search(r'[&\[\]()=]|\.\.\.', p):
            return None
        out.append((p[:m.start()].strip(), m.group(1)))
    return out


def _param_name(name):
    """A parameter name as a whole word that is not a member after '.' or '->' ('a>b' still reads b)."""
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
    """A name or literal that reads the same however often it is evaluated: not a volatile
    local or parameter, and not a macro (an object-like macro can stand for anything)."""
    if not SIMPLE_ARG.match(a):
        return False
    a = a.strip()
    if a in volatile:
        return False
    return not (context and re.search(r'^[ \t]*#[ \t]*define[ \t]+%s\b' % re.escape(a), context.text, re.M))


def _declared_more_than_once(name, text):
    """Whether name has more than one definition or prototype in text (overloads, or a prototype
    besides the definition): the call might not be the definition the helper table holds."""
    n = 0
    for m in re.finditer(r'^[ \t]*(?:[A-Za-z_][\w:]*[ \t*&]+)+\**[ \t]*%s[ \t]*\(' % re.escape(name), text, re.M):
        words = re.findall(r'[A-Za-z_]\w*', m.group(0))
        if len(words) >= 2 and words[-2] not in KEYWORDS:
            n += 1
    return n > 1


def mut_inline_helper(body, rng, context=None):
    """A call to a file-local helper (static or PRIVATE) defined in the
    function's own file whose body is one 'return e;' -> e itself, cast to the
    helper's return type, with each parameter replaced by its argument cast to
    the parameter's type (so a narrowing or a float conversion stays). An
    argument the expression reads other than exactly once must be a plain name
    or literal, so nothing is evaluated twice and no call is dropped; in an
    expression with '?', '&&' or '||', where a read can be skipped, every
    argument must be. A plain name is not a volatile local or a macro. Left
    alone: a name with more than one definition or prototype (an overload
    could be the one called), a helper whose expression has a comment, and
    one whose expression reads a name the function has a local or parameter
    of (it would read the local)."""
    own = getattr(context, 'own', None) if context else None
    if not own:
        return None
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
    if not helpers:
        return None
    volatile = _volatile_names(body, context)
    cands = []
    for m in re.finditer(r'(?<![\w.])(?<!->)(?P<name>' + '|'.join(map(re.escape, helpers)) + r')\s*\(', body):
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


ALIAS_DECL = re.compile(r'^(?P<indent>[ \t]*)(?P<type>' + TYPE + r')(?P<ptr>' + POINTERS + r')\s*(?P<ref>&)?\s*'
                        r'(?P<name>[A-Za-z_]\w*)\s*=\s*(?P<amp>&)?\s*(?P<lv>' + LVALUE + r')\s*;\s*$')


def _unconst(t):
    return re.sub(r'\s+', ' ', re.sub(r'\bconst\b', ' ', t or '')).replace(' *', '*').strip()


def _writes_variable(line, name):
    """Whether a line assigns, increments or takes the address of the variable name (not a member so named)."""
    n = r'(?<![\w.>])%s\b' % re.escape(name)
    return re.search(n + r'\s*(?:(?:<<|>>|[-+*/%&|^])?=(?!=)|\+\+|--)|(?:\+\+|--)\s*' + n
                     + r'|(?<!&)&\s*' + n + r'(?!\s*(?:->|\.|\[))', line) is not None


def _writes_memory(line):
    """Whether a line stores through memory (a dereference, an element or a field), not a plain local."""
    flat = _squash(line)
    m = re.search(r'([^=;{}]*?)(?<![=!<>])(?:=(?!=)|\+=|-=|\*=|/=|%=|&=|\|=|\^=|<<=|>>=)', flat)
    if m and re.search(r'[*\[>.]', m.group(1)):
        return True
    return re.search(r'\+\+|--', flat) is not None and re.search(r'\*|->|\[', flat) is not None


def _lvalue_names(lv):
    """The variable names an lvalue reads (its root and the names in its indices), not its members."""
    return set(re.findall(r'(?<![\w.>])[A-Za-z_]\w*', lv)) - KEYWORDS


def _lvalue_pointers(lv):
    """The prefixes of an lvalue chain that are loaded from memory and then followed by '->'
    (a->b in a->b->c), and a field indexed as a pointer (a->b[i], a.b[i]): pointers a call
    or a store could change."""
    flat = _squash(lv)
    out = [flat[:m.start()] for m in re.finditer(r'->', flat) if re.search(r'(?:->|\.|\])[A-Za-z_]\w*$|\]$', flat[:m.start()])]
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


def _in_literal(spans, pos):
    return any(a <= pos < b for a, b in spans)


def _scope_end(body, pos, pairs):
    """The end of the block a declaration at pos lives in (its '}', or the body's end)."""
    o = _enclosing(body, pos, pairs)
    return pairs[o] if o is not None else len(body)


def mut_remove_alias(body, rng, context=None):
    """A local that only aliases something else -> that thing at each use:
    'T *r = &x;' (x a name or an lvalue chain) read as *r, r-> or r, or
    'T &r = x;' read as r. Left alone when:
    - the lvalue has a side effect (r = &a[i++] would step i at each use);
    - the alias's type is not known to be the aliased object's (a const
      reference to another type binds a copy), or it is declared volatile;
    - anything from the declaration to the end of its block (so a loop that
      goes round again counts) writes a name the lvalue reads (its root, an
      index) or a pointer in its chain, or takes a pointer alias's address,
      or writes the pointer alias itself;
    - the body takes the address of a name the lvalue reads anywhere (a write
      through that pointer would not show);
    - a call comes in that range and the address depends on memory: a pointer
      loaded from a field or an element, a global the chain goes through or
      indexes, or an index that reads memory;
    - the declaration is the unbraced body of a control statement, the name is
      declared twice, or it appears in a comment or a string."""
    lines = body.split('\n')
    types = declared_types(body, context)
    pairs = _brace_map(body)
    spans = _literal_spans(body)
    starts = [0]
    for l in lines[:-1]:
        starts.append(starts[-1] + len(l) + 1)
    cands = []
    for i, line in enumerate(lines):
        m = ALIAS_DECL.match(line)
        if not m or m.group('type').split()[0] in KEYWORDS or 'volatile' in m.group('type') + m.group('ptr'):
            continue
        ref, amp = m.group('ref'), m.group('amp')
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
        if amp and any(re.search(r'(?<!&)&\s*%s\b' % name, l) for l in span):
            continue                                            # the pointer's address (a reference's is lv's)
        if amp and any(_writes_variable(re.sub(r'\*\s*%s\b' % name, '', l), name) for l in span):
            continue                                            # the pointer itself moves
        if any(_writes_variable(l, n) for n in _lvalue_names(lv) for l in span):
            continue
        others = '\n'.join(lines[:i] + lines[i + 1:])
        if any(re.search(r'(?<!&)&\s*%s\b(?!\s*(?:->|\.|\[))' % re.escape(n), others) for n in _lvalue_names(lv)):
            continue                                            # a pointer to it could write it unseen
        if any(_writes_chain(l, p) for p in _lvalue_pointers(lv) for l in span):
            continue
        if _reads_memory(lv, types) and any(_has_call(l) or _writes_memory(l) for l in span):
            continue
        cands.append((i, uses, name, lv, bool(amp)))
    if not cands:
        return None
    i, uses, name, lv, pointer = rng.choice(cands)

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
        # (x) -> x only where the parentheses are the operand's own: not after a name, a keyword, ')' or ']'
        # (a call's, an if's or sizeof's, a cast's), and before a postfix operator or the operand's end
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

HELPER_DEF = re.compile(r'^[ \t]*(?P<pre>(?:(?:static|PRIVATE|inline|__inline|__forceinline)[ \t]+)+)'
                        r'(?P<ret>(?:const[ \t]+)?[A-Za-z_]\w*(?:[ \t]*\*)*)[ \t]*\b(?P<name>[A-Za-z_]\w*)[ \t]*'
                        r'\((?P<params>[^()]*)\)\s*\{', re.M)
MACRO_DEF = re.compile(r'^[ \t]*#[ \t]*define[ \t]+(?P<name>[A-Za-z_]\w*)\((?P<params>[\w \t,]*)\)[ \t]+(?P<body>[^\n]+?)[ \t]*$',
                       re.M)
HELPER_STORE = re.compile(r'(?P<lhs>[A-Za-z_]\w*\s*->\s*[A-Za-z_]\w*(?:\s*(?:\.|->)\s*[A-Za-z_]\w*)*)\s*=(?!=)\s*(?P<rhs>[^;]+)')
PURE = re.compile(r'[^;{}]*')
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
    usable: bool       # defined where the function can call it (a header, or its file before it)

    @cached_property
    def words(self):
        """The names the code it stands for must contain (its words but the parameters and members)."""
        params = {n for _, n in self.params}
        return {w for w in re.findall(r'(?<![\w.>])[A-Za-z_]\w*', ' '.join(self.parts))
                if w not in params and w not in KEYWORDS}


def _number_type(e):
    """The type of a number literal as the compiler reads it, or None: 0.5f real, 0.5 double,
    1u and 0x80000000 (too big for long) dword, other integers long."""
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
    """The type of an arithmetic expression after the usual conversions: real
    when an operand is real, dword when one is unsigned, long for the other
    integers, bool for a comparison or a logical operator; None when unknown."""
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
    got = [_arith_type(leaf, types, context) for leaf in leaves]
    if None in got or any(t.endswith('*') for t in got):
        return None
    if names & {'<<', '>>'}:
        got = got[:1]
    if any(t in ('real', 'float', 'double') for t in got):
        return 'double' if 'double' in got else 'real'
    if any(_unconst(t) in ('dword', 'unsigned long', 'unsigned int', 'unsigned') for t in got):
        return 'dword'
    return 'long' if all(t in WIDTHS or t == 'int' for t in got) else None


def _same_type(a, b):
    a, b = _unconst(a), _unconst(b)
    return a is not None and a != '' and (a == b or {a, b} <= {'long', 'int'})


def _helpers(context):
    """The helpers and function-like macros the function's file defines (before
    the function, to be called) or includes."""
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
        if last and last.group('p') in pointers and ret != 'void':
            stmts = stmts[:-1]
        elif ret != 'void':
            continue
        if stmts and all((s_ := HELPER_STORE.fullmatch(s)) and re.match(r'\s*(\w+)', s_.group('lhs')).group(1) in pointers
                         and '(' not in s_.group('rhs') for s in stmts):
            out.append(_Helper('stmts', m.group('name'), ret, params, stmts, own, usable))
    for m in MACRO_DEF.finditer(text):
        body, names = m.group('body').strip(), [p.strip() for p in m.group('params').split(',') if p.strip()]
        if any(c in body for c in '#;{}\\') or body.startswith('//') or not names or len(set(names)) != len(names):
            continue
        if any(re.search(r'(?:\.|->)\s*%s\b' % re.escape(p), body) for p in names) or '//' in body or '/*' in body:
            continue
        own = m.start() < own_end
        usable = not own or start is None or m.start() < start
        out.append(_Helper('macro', m.group('name'), '', [(None, p) for p in names], [body], own, usable))
    names = Counter(h.name for h in out) + Counter(m.group('name') for m in HELPER_DEF.finditer(text)
                                                    if _helper_params(m.group('params')) is None)
    out = [h for h in out if names[h.name] == 1]            # an overload, or a macro defined twice: leave it be
    context._cache['helpers'] = out
    return out


def _template(part, helper, defined):
    """A regex for the code a helper's expression or statement stands for: its
    text with each parameter a capture (a pointer parameter before '->' takes
    'x.' or 'p->'), whitespace free, parentheses around a parameter optional.
    defined: the parameters captured so far (later ones are back references).
    Returns a list of variant patterns (one per choice of the optional parentheses)."""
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
                    if g not in seen:
                        out.append((pat + sep + x, seen | {g}))
                    else:
                        out.append((pat + sep + x, seen | {g}))
                else:
                    out.append((pat + sep + x, seen | {g}))
            variants = out[:16]
            k += 3 if wrapped else (2 if arrow else 1)
            prev_word = False
            continue
        word = re.match(r'\w', tok) is not None
        sep = r'\s+' if word and prev_word else r'\s*'
        variants = [(pat + sep + re.escape(tok), seen) for pat, seen in variants]
        prev_word = word
        k += 1
    return [(pat[3:] if pat.startswith(r'\s*') else pat, seen) for pat, seen in variants]


def _seen(variants):
    """The parameters a template has captured so far (p> for one read as p->)."""
    return variants[0][1] if variants else set()


def _pure(text):
    """No call, assignment, increment or decrement."""
    return CALLEE.search(re.sub(r'\(\s*[A-Za-z_][\w \t]*\**\s*\)', ' ', text)) is None \
        and not re.search(r'(?:\+\+|--|(?<![=!<>])=(?!=))', text)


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
    pre, post = body[:s].rstrip(), body[e:].lstrip()
    if atomic:
        return (not re.search(r'(?:[\w)\].]|->)$', pre) or re.search(r'\b(?:return|case)$', pre) is not None) \
            and not re.match(r'\w', post)
    before = (pre.endswith(('(', ',', '[', '?')) or re.search(r'\breturn$', pre) is not None
              or (pre.endswith('=') and not re.search(r'(?:[=!<>]|<<|>>)=$', pre)))
    return before and post[:1] in (')', ',', ';', ']', '?', ':')


def _collapse_patterns(h, context):
    """The compiled patterns of the code helper h stands for, and whether that code is a postfix
    expression (so a call can stand anywhere it does); None when h cannot be collapsed into."""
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
    """The call's arguments from a template match, or None when the call could
    compute something else: an argument with a side effect, one whose type is
    not the parameter's (helpers only), or, for stores (stmts), one that the
    stores could change (anything but a literal, a local or parameter whose
    address is not taken, or the address of one). Argument types are the
    usual conversions' (_arith_type), so (x + y) with real x is real and 0.5
    is a double. No volatile name may be in the code."""
    body = m.string
    volatile = _volatile_names(body, context)
    if volatile & set(re.findall(r'[A-Za-z_]\w*', m.group(0))):
        return None                                             # a call would read a volatile name another number of times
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
        spans_, end = got
        args = [body[s:e].strip() for s, e in spans_]
        if args == [''] and not h.params:
            args = []
        if len(args) != len(h.params):
            continue
        # #1002's single-read rule: an argument read other than once, or in an expression where a read can be
        # skipped, must be a plain name or literal (not volatile, not a macro), or for a helper a local's address
        if any((conditional or len(re.findall(_param_name(p) if h.kind != 'macro' else r'\b%s\b' % re.escape(p), whole)) != 1)
               and not _plain_arg(a, volatile, context)
               and not (h.kind != 'macro' and re.fullmatch(r'&\s*[A-Za-z_]\w*', a) and a.lstrip('&').strip() not in volatile)
               for (_, p), a in zip(h.params, args)):
            continue
        if h.kind == 'macro':
            raw = dict((p, a) for (_, p), a in zip(h.params, args))
            alt = '|'.join(map(re.escape, raw))

            # as the preprocessor does: each parameter becomes its argument's text, nothing added; the
            # parentheses the body puts around a name or a literal go (they change nothing)
            def put(x):
                if x.group(2):
                    a, before, after = raw[x.group(2)], x.string[:x.start()], x.string[x.end():]
                    if before[-1:] in OPERATOR_CHARS and a[:1] in OPERATOR_CHARS:
                        a = ' ' + a                         # '-x' with '-y' must not paste as '--y'
                    if after[:1] in OPERATOR_CHARS and a[-1:] in OPERATOR_CHARS:
                        a = a + ' '
                    return a
                a, before, after = raw[x.group(1)], x.string[:x.start()], x.string[x.end():]
                call_or_cast = re.search(r'[\w\])]\s*$', before) or re.match(r'\s*[\w(]', after)
                if _plain_arg(a, volatile, context) and not call_or_cast:
                    if before[-1:] in OPERATOR_CHARS and a[:1] in OPERATOR_CHARS:
                        a = ' ' + a                             # '-x' with '-y' must not paste as '--y'
                    if after[:1] in OPERATOR_CHARS and a[-1:] in OPERATOR_CHARS:
                        a = a + ' '
                    return a
                return f'({a})'
            new = re.sub(r'\(\s*(%s)\s*\)|(?<![\w.])(?<!->)\b(%s)\b' % (alt, alt), put, h.parts[0])
            if _parenthesized(new) and _postfix(new[1:-1]):
                new = new[1:-1]
            before, after = body[:m.start()], body[end:]
            if before[-1:] in OPERATOR_CHARS and new[:1] in OPERATOR_CHARS:
                new = ' ' + new                                 # '-' then '-x' must not read as '--x'
            if after[:1] in OPERATOR_CHARS and new[-1:] in OPERATOR_CHARS:
                new = new + ' '
            out.append((m.start(), end, new))
        elif h.kind == 'expr':
            # '&x' for a pointer parameter of x's type reads as x. before a member
            arrows = {p: a.lstrip('&').strip() + '.' for (t, p), a in zip(h.params, args)
                      if re.fullmatch(r'&\s*[A-Za-z_]\w*', a) and _same_type(_arith_type(a, types, context), t)}
            lookup = {p: _cast_arg(a, t, types, context) for (t, p), a in zip(h.params, args)}
            new = _substitute(h.parts[0], lookup, arrows)
            c = re.match(r'\(\s*(?P<t>' + TYPE + POINTERS + r')\s*\)', new)
            if c and _unconst(_normal(c.group('t').replace('*', ' '), c.group('t').count('*'))) == _unconst(h.ret) \
                    and _postfix(new[c.end():]):
                out.append((m.start(), end, f'({new})'))       # already a cast to the return type
            else:
                out.append((m.start(), end, f'(({h.ret})({new}))'))
        else:
            line_start = body.rfind('\n', 0, m.start()) + 1
            if body[line_start:m.start()].strip() or not re.match(r'\s*;[ \t]*(?:\n|$)', body[end:]):
                continue                                        # not a statement of its own
            if _controlled(body, m.start()):
                continue                                        # the unbraced body of an if or a loop: one statement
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
            if not ok or {v[:-1] for v in arrows.values() if v.endswith('.')} & set(lookup.values()):
                continue
            indent = body[line_start:m.start()]
            lines = []
            for s in h.parts:
                lines.append(f'{indent}{_substitute(s, lookup, arrows)};')
            out.append((line_start, semi, '\n'.join(lines)))
    return out


def _substitute(text, lookup, arrows):
    """text with each parameter (not a member so named) replaced in one pass: by arrows[p] where
    it is followed by '->' and arrows has it, by lookup[p] elsewhere."""
    if not lookup:
        return text

    def one(x):
        p, arrow = x.group(1), x.group(2)
        if arrow and p in arrows:
            return arrows[p]
        return lookup[p] + (arrow or '')
    return re.sub(r'(?<![\w.])(?<!->)(%s)\b(\s*->\s*)?' % '|'.join(map(re.escape, lookup)), one, text)


def _cast_arg(a, t, types, context):
    plain = _plain_arg(a, set(), context)                      # a macro name goes in parentheses
    if _same_type(_arith_type(a, types, context), t):
        return a if plain else f'({a})'
    return f'(({t}){a})' if plain else f'(({t})({a}))'


def mut_existing_helper(body, rng, context=None):
    """Code <-> a call of a helper or function-like macro that the function's
    file already defines or includes, both ways, only where the two compute the
    same thing. Collapsing: the code must be the helper's expression (or its
    run of stores through pointer parameters, or the macro's body) with the
    parameters substituted, in the same operand order; every argument must be
    free of side effects and, for a helper, of the parameter's type; the
    result's type must be the helper's return type; for stores, an argument
    must be a literal, a local or parameter whose address is not taken, or the
    address of one. Expanding: a call -> the code, with #1002's argument casts
    and single-read rule (a helper's expression is cast to its return type; a
    macro is substituted as the preprocessor does, nothing added). Types are
    the usual conversions' (_arith_type: 0.5 is a double, (x + y) with real x
    is real). Never: stores in or out of the unbraced body of a control
    statement, code with a volatile name, a macro in a collapsed argument,
    code in a comment or a string. Same-file one-expression
    helpers are mut_inline_helper's to expand, and TEST_FIELD_BIT is
    mut_test_field_bit's. A helper (not a macro) is left alone where the
    function has a local or parameter named like a global, type or function
    the helper's code uses."""
    helpers = _helpers(context)
    if not helpers:
        return None
    types = declared_types(body, context)
    cands = []
    words = set(re.findall(r'[A-Za-z_]\w*', body))
    for h in helpers:
        if h.name == 'TEST_FIELD_BIT' or (h.kind != 'macro' and h.words & set(types)):
            continue  # mut_test_field_bit's; or a name the helper's code reads is a local here, so it would read another
        if h.usable and h.words <= words:
            cands += _collapse(body, h, context, types)
        if not (h.kind == 'expr' and h.own) and h.name in words:
            cands += _expand(body, h, context, types)
    if not cands:
        return None
    s, e, new = rng.choice(cands)
    return body[:s] + new + body[e:]


TESTED_FIELD = re.compile(r'(?:(?<=if \()|(?<=while \()|(?<=!)|(?<=&& )|(?<=\|\| ))(?P<f>' + FIELD
                          + r')(?=\s*(?:\)|&&|\|\|))')


def mut_test_field_bit(body, rng, context=None):
    """A field or global read as a condition (in an if or while, after '!',
    '&&' or '||') <-> TEST_FIELD_BIT(field), the repository's (bool) cast of
    a bit field (base_definitions.h), when the function's file has the macro."""
    if not context or 'TEST_FIELD_BIT' not in context.text:
        return None
    cands = []
    for m in re.finditer(r'TEST_FIELD_BIT\(\s*(?P<f>' + FIELD + r')\s*\)', body):
        if body[:m.start()].endswith(('if (', 'while (', '!', '&& ', '|| ')) \
                and re.match(r'\s*(?:\)|&&|\|\|)', body[m.end():]):   # only where it is tested, as the other way
            cands.append((m.start(), m.end(), m.group('f')))
    for m in TESTED_FIELD.finditer(body):
        if body[max(0, m.start() - 15):m.start()].endswith('TEST_FIELD_BIT('):
            continue
        cands.append((m.start(), m.end(), f'TEST_FIELD_BIT({m.group("f")})'))
    if not cands:
        return None
    s, e, new = rng.choice(cands)
    return body[:s] + new + body[e:]


NAMED_TEST = re.compile(r'^(?P<indent>[ \t]*)bool\s+(?P<name>test\d+)\s*=\s*(?P<cond>.+);\s*$')


def mut_name_test(body, rng, context=None):
    """'if (A || B) S' <-> 'bool test0 = A || B; if (test0) S': a whole test,
    with && or || in it or a comparison, held in a named bool (a flag local:
    kept only in a byte match). The way back takes a bool named so that is
    read only by the if below it."""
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
    """A local declared with a constant (or no) value moves into the innermost
    block that holds every use of it, as its first statement: 'long i = 0;
    if (p) { ... i ... }' -> 'if (p) { long i = 0; ... }'. Only when no
    loop lies between (a loop's body would start the value again each time
    round) and the block is not a switch's."""
    lines = body.split('\n')
    starts = [0]
    for line in lines[:-1]:
        starts.append(starts[-1] + len(line) + 1)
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
    line = lines[i]
    first = next(k for k in range(len(lines)) if starts[k] > block)
    unit = _indent_unit(body)
    inner = _indent(lines[first]) if lines[first].strip() and lines[first].strip() != '}' else \
        _indent(lines[first - 1]) + unit
    moved = inner + line.strip()
    lines.insert(first, moved)
    del lines[i]
    return '\n'.join(lines)



TYPED_MUTATIONS = [mut_reorder_fields, mut_move_statement, mut_hoist_argument, mut_inline_local, mut_cache_field, mut_uncache_field,
                   mut_zero_compare, mut_early_return, mut_volatile_local, mut_retype_wide, mut_recast,
                   mut_redundant_cast, mut_do_while, mut_single_exit, mut_inline_helper, mut_test_field_bit,
                   mut_remove_alias, mut_existing_helper, mut_name_test, mut_narrow_scope]
WEIGHTS.update(dict.fromkeys(TYPED_MUTATIONS, 1))  # drawn only with --anneal (run_fast's anneal)
PARSE_ERRORS = (ValueError, IndexError)  # unbalanced text (match_brace), a declaration with nowhere to go


def mutate(body, rng, count=None, mutations=None, context=None):
    """Applies count random mutations (by default 1 or 2), each drawn from
    mutations (by default MUTATIONS) by WEIGHTS; None when none applies.
    context is what the typed mutations (TYPED_MUTATIONS) read; one that
    cannot parse the body applies nowhere."""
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


# ------------------------------------------------------------------ scoring

class Scorer:
    """Builds a scratch root and scores variants of one function's source file.
    image, if given, is where the build links the image (see build.build)."""

    def __init__(self, va, root, xdk=None, image=None):
        self.va, self.root, self.xdk, self.image = va, root, xdk, image
        retail_path = retail_xbe_path()
        if not os.path.exists(retail_path):
            raise SystemExit(f'retail XBE not found at {retail_path}')
        self.retail = Xbe(retail_path)
        self.rows = read_rows(FUNCTIONS_CSV)
        self.row = self.rows.get(va)
        if self.row is None:
            raise SystemExit(f'{va:#x} is not a function start in config/functions.csv')
        self.hi = max(s.va + s.vsize for s in self.retail.sections)
        marked = [m for m in build.marked_sources(root) if m.retail == va]
        if not marked:
            raise SystemExit(f'no @retail {va:#x} marker in src/')
        self.marked = marked[0]
        self.path = os.path.join(root, self.marked.path)

    def build(self):
        """Builds the scratch root: (map path, image path)."""
        if self.image is None:
            return (build.build(self.root, self.xdk, jobs=BUILD_JOBS, reuse=True),
                    os.path.join(self.root, 'build', build.EXE_NAME))
        return build.build(self.root, self.xdk, image=self.image, jobs=BUILD_JOBS, reuse=True), self.image

    def score_text(self, text):
        """Writes text as the source file and returns (score, first-difference text)."""
        with open(self.path, 'w', encoding='utf-8', newline='') as f:
            f.write(text)
        try:
            return self.score_image(*self.build())
        except (SystemExit, StopIteration, ValueError, OSError, KeyError):
            return WORST, 'build failed'

    def score_image(self, map_path, exe_path):
        """(score, first-difference text) of the function in a built image."""
        try:
            linkmap = LinkMap.read(map_path)
            image = Pe(exe_path)
            marked = build.marked_sources(self.root)
            stubs = build.stub_sources(self.root)
            standin_calls = check.StandinCalls(linkmap, image, marked)
            identity = check.Identity(linkmap, self.rows, marked + stubs, standin_calls)
            m = next(m for m in marked if m.retail == self.va)
            symbol = check.resolve(linkmap, m, standin_calls)
            # resolve returns None when the linker folded this variant into an
            # identical function, or nothing references it. That is a failed
            # candidate, not a crash: aborting here would throw away the search.
            if symbol is None:
                return WORST, 'not in the image'
            start, end = linkmap.extent(symbol)
            theirs = self.retail.read(self.va, int(self.row['size']))
            absolute, relative = sorted(image.fixups), sorted(linkmap.rel_fixups)
            window = (start - 3, end)
            status, first, lines, length = check.check_function(
                image.read(start, end - start), start, theirs, self.va,
                check._within(absolute, *window), _within_all(relative, window), self.retail.base, self.hi, identity)
        except (SystemExit, StopIteration, ValueError, OSError, KeyError):
            return WORST, 'build failed'
        if first is None:
            return 0, 'MATCH'
        wrong = [l for l in lines if l.startswith('  !!')]
        score = max(len(wrong), 1)
        if len(wrong) > 0 and length != len(theirs):
            score += abs(length - len(theirs)) // 4
        return score, wrong[0].strip() if wrong else f'difference at +{first:#x}'


def _within_all(fixups, window):
    return check._within(fixups, *window)


# ------------------------------------------------------------ reduced image

class FastScorer(Scorer):
    """A Scorer that builds a reduced image (see reduced_units): only the
    target's source is recompiled, and the link leaves out most of the program.
    The image is linked to image; include lists symbols the link takes in (see
    library_symbols). Scores come from the same comparison as the full
    image's."""

    def __init__(self, va, root, image, xdk=None, depth=None, include=()):
        super().__init__(va, root, xdk, image)
        self.units = reduced_units(va, self.rows, build.marked_sources(root) + build.stub_sources(root), depth)
        self.include = include

    def build(self):
        return build.build(self.root, self.xdk, units=self.units, image=self.image, include=self.include,
                           jobs=BUILD_JOBS, reuse=True), self.image


def prepare_scratch(scratch):
    # only the build caches: a working tree's build/ also holds reports and images
    for d in ('src', 'include', 'config', *(os.path.join('build', b) for b in ('obj', 'gen', build.D3D_FOLDER))):
        s = os.path.join(ROOT, d)
        if os.path.isdir(s):
            shutil.copytree(s, os.path.join(scratch, d), copy_function=shutil.copy2)
    # A generated stand-in unit names its source by absolute path, so the copies
    # still name the working tree's source. Repoint them at this root's copy, or
    # the build regenerates every unit and recompiles all ~1800 objects before
    # the search's first try.
    gen_dir = os.path.join(scratch, 'build', 'gen')
    for name in (os.listdir(gen_dir) if os.path.isdir(gen_dir) else ()):
        if not name.endswith('.cpp'):
            continue
        path = os.path.join(gen_dir, name)
        with open(path, encoding='utf-8') as f:
            text = f.read()
        fixed = text.replace(ROOT + os.sep, scratch + os.sep)
        if fixed != text:
            with open(path, 'w', encoding='utf-8', newline='') as f:
                f.write(fixed)
    # The working tree's headers can be newer than its objects (a fresh checkout
    # or a header edit since the last build). The copies are exact, so the
    # objects are still valid; stamp them newer than everything copied, or every
    # scratch build recompiles every source. Only the function's edited source
    # (and anything genuinely changed in this scratch) should be stale. An
    # object whose source is newer than it was stale in the working tree
    # already (an edit not yet built there): drop the copy so the scratch
    # builds it, or a stale stub object would define a symbol its edited source
    # now defines too.
    obj_dir = os.path.join(scratch, 'build', 'obj')
    for dirpath, _, names in os.walk(obj_dir):
        for name in names:
            if not name.endswith('.obj'):
                continue
            path = os.path.join(dirpath, name)
            source = _object_source(name[:-len('.obj')], scratch)
            if source and os.path.getmtime(source) > os.path.getmtime(path):
                os.remove(path)
            else:
                os.utime(path, None)


def _object_source(stem, root):
    """The source whose change makes build/obj/<stem>.obj stale, or None when
    no source of that name exists (a generated object, or a source renamed
    since the last build)."""
    if stem.startswith('stubs_'):
        path = os.path.join(root, 'src', 'stubs', stem[len('stubs_'):] + '.cpp')
    elif stem.startswith('standard_'):
        path = os.path.join(root, 'src', stem[len('standard_'):] + '.cpp')
    else:
        path = os.path.join(root, 'src', stem + '.cpp')
    return path if os.path.exists(path) else None


def new_scratch():
    # inside the working tree, not the system temp folder, which sandboxed
    # agents may not be allowed to write
    parent = os.path.join(ROOT, 'build', 'permute')
    os.makedirs(parent, exist_ok=True)
    # not tempfile.mkdtemp: on Windows its folder gets an owner-only ACL, which
    # a sandboxed agent's restricted token can't write into
    while True:
        path = os.path.join(parent, 'scratch_' + secrets.token_hex(4))
        try:
            os.mkdir(path)
            return path
        except FileExistsError:
            pass


@dataclass
class Result:
    baseline: int
    best: int
    text: str
    original: str
    tries: int
    seconds: float
    note: str = ''
    # --fast: baseline and best are still full-build scores; these are the reduced image's
    fast_baseline: int = None
    fast_best: int = None
    confirmations: int = 0
    # --anneal: why the search ended, worse variants the walk took, restarts,
    # and how many variants scored each reduced-image score
    end: str = ''
    uphill: int = 0
    restarts: int = 0
    scores: dict = None
    # --batch: what the batch sieve did (SieveStats)
    sieve: object = None


def run(va, tries=200, seed=0, time_limit=None, scratch=None, log=print):
    rng = random.Random(seed)
    own = scratch is None
    scratch = scratch or new_scratch()
    try:
        prepare_scratch(scratch)
        scorer = Scorer(va, scratch)
        with open(os.path.join(ROOT, scorer.marked.path), encoding='utf-8', newline='') as f:
            original = f.read()
        start, end = find_body(original, va)
        prefix, body, suffix = original[:start], original[start:end], original[end:]
        t0 = time.time()
        best_score, note = scorer.score_text(original)
        baseline, best_body = best_score, body
        log(f'baseline: {best_score} differing instructions ({note})')
        seen = {body: best_score}
        done = 0
        while done < tries and best_score > 0 and (time_limit is None or time.time() - t0 < time_limit):
            candidate = None
            for _ in range(50):
                candidate = mutate(best_body, rng)
                if candidate is not None and candidate not in seen:
                    break
                candidate = None
            if candidate is None:
                log('no new mutations available')
                break
            done += 1
            score, note = scorer.score_text(prefix + candidate + suffix)
            seen[candidate] = score
            if score <= best_score:
                if score < best_score:
                    log(f'try {done}: {score} ({note})')
                best_score, best_body = score, candidate
        seconds = time.time() - t0
        return Result(baseline, best_score, prefix + best_body + suffix, original, done, seconds, note)
    finally:
        if own:
            shutil.rmtree(scratch, ignore_errors=True)


# --------------------------------------------------------------- --fast search

class Greedy:
    """The default walk: a variant becomes the position when its reduced-image
    score is no worse than the position's, and the search ends when the
    position has no new variants."""
    stall = None  # tries without a new best before a restart: never
    rounds = 1  # rounds of 50 attempts at a new variant before the search gives up

    def count(self, rng):
        return None  # mutate's own: one or two mutations

    def accepts(self, delta, progress, rng):
        return delta <= 0


class Anneal:
    """--anneal: simulated annealing on the reduced image's scores. A variant
    that scores delta worse than the position still becomes the position with
    probability p ** (delta / typical): typical is the median of the worse
    deltas seen so far (a failed build aside, which is never taken), and p
    falls from start to end as the run goes on (progress, 0 to 1). So a
    typical worse variant is taken one time in ten at first and one in two
    hundred at the end, whatever the scale of a function's scores: a near
    miss's neighbours score 3 to 20 worse, where a fixed temperature takes
    none or all. After stall tries without a new best the walk restarts,
    from the best and from the original in turn; so it does when the position
    has no new variants, with one more mutation each round, and the search
    ends only when rounds of that find nothing new. A proposal applies one
    mutation, or sometimes two to four."""

    def __init__(self, start=0.1, end=0.005, stall=30, rounds=4, more=0.35):
        self.start, self.end, self.stall, self.rounds, self.more = start, end, stall, rounds, more
        self.deltas = []  # the worse deltas seen, sorted

    def probability(self, delta, progress):
        p = self.start * (self.end / self.start) ** min(max(progress, 0.0), 1.0)
        typical = self.deltas[len(self.deltas) // 2] if self.deltas else 1
        return p ** (delta / typical)

    def count(self, rng):
        n = 1
        while n < 4 and rng.random() < self.more:
            n += 1
        return n

    def accepts(self, delta, progress, rng):
        if delta <= 0:
            return True
        if delta >= WORST // 2:  # a failed build
            return False
        bisect.insort(self.deltas, delta)
        return rng.random() < self.probability(delta, progress)


class FastSearch:
    """The state of a --fast search, shared by its workers. The search walks on
    scores from the reduced image: strategy (Greedy, the default, or Anneal)
    says whether a variant becomes the walk's position. A variant that scores
    better than the best's reduced-image score is first confirmed: confirm (a
    full build) scores it, and it becomes the best, and the position, only
    when that score beats the best's full score. The best is the only variant
    ever written, so every written variant's score comes from a full build:
    baseline, the original's full score, to start with. Variants come from
    mutate with mutations and context; seen holds every variant proposed, so
    none is scored twice. progress (0 to 1) is how far the run has gone."""

    def __init__(self, prefix, body, suffix, confirm, baseline, log=print, strategy=None, mutations=None,
                 context=None, fast_baseline=None):
        self.prefix, self.original, self.suffix = prefix, body, suffix
        self.confirm, self.log = confirm, log
        self.strategy = strategy or Greedy()
        self.mutations, self.context = mutations, context
        self.progress = lambda: 0.0
        self.lock = threading.Lock()  # guards the state below
        self.confirming = threading.Lock()  # one full build at a time
        self.walk, self.walk_score = body, fast_baseline  # the position and its reduced-image score
        self.fast_baseline = fast_baseline
        self.best, self.best_score = body, baseline  # the best and its full-build score
        self.best_fast = fast_baseline  # the best's reduced-image score
        self.baseline = baseline
        self.seen = {body}
        self.tries = 0
        self.confirmations = 0
        self.stalled = 0  # tries since the last new best or restart
        self.scores = Counter()  # how many variants scored each reduced-image score
        self.uphill = 0  # worse variants the walk took
        self.restarts = 0
        self.end = ''  # why the search ended, when it ended on its own
        self.done = False
        self.codes = {}  # --batch: a code key -> (reduced-image score, note, try) of the first variant with that code
        self.sieve = SieveStats()

    def text(self, body):
        return self.prefix + body + self.suffix

    def start(self, score, note):
        """Records the original's reduced-image score (the caller may already
        have scored it, so each worker does not)."""
        with self.lock:
            if self.fast_baseline is None:
                self.fast_baseline = self.walk_score = self.best_fast = score
                self.log(f'baseline: {score} differing instructions on the reduced image ({note})')
                if score != self.baseline:
                    self.log(f'warning: the reduced image scores the original {score}, the full image '
                             f'{self.baseline}; reduced-image scores may not follow full ones for this function')
            elif score != self.fast_baseline:
                self.log(f'warning: a worker scored the original {score}, not {self.fast_baseline}')

    def restart(self, why):
        """Moves the walk back to the best or, every other time, the original."""
        self.restarts += 1
        to_best = self.restarts % 2 == 1
        self.walk, self.walk_score = (self.best, self.best_fast) if to_best else (self.original, self.fast_baseline)
        self.stalled = 0
        self.log(f'restart {self.restarts} from the {"best" if to_best else "original"} ({why})')

    def propose(self, rng, tries):
        """(a new variant of the position, its try number), or (None, None) when
        the search is over or no new variant turns up."""
        with self.lock:
            if self.done or self.tries >= tries:
                if not self.done:
                    self.end = 'tries'
                return None, None
            if self.strategy.stall is not None and self.stalled >= self.strategy.stall:
                self.restart(f'no new best in {self.stalled} tries')
            for round_ in range(self.strategy.rounds):
                if round_:
                    self.restart('no new variants of the position')
                for _ in range(50):
                    count = self.strategy.count(rng)
                    candidate = mutate(self.walk, rng, count and count + round_, self.mutations, self.context)
                    if candidate is not None and candidate not in self.seen:
                        self.seen.add(candidate)
                        self.tries += 1
                        return candidate, self.tries
            self.log('no new mutations available')
            self.done, self.end = True, 'no new mutations'
            return None, None

    def offer(self, candidate, score, note, n, rng=None, confirm=True):
        """Takes a variant's reduced-image score: confirms it if it beats the
        best's, else lets the strategy say whether the walk moves to it.
        confirm False (a --batch repeat, whose code was already offered) never
        confirms: the strategy alone says whether the walk moves to it, unless
        it scores under the best's reduced-image score: its code's first
        variant was then confirmed, and the full image rejected it (the best's
        reduced-image score only falls), so it is skipped, as that variant
        was; the walk never sits on a code the full image did not take."""
        with self.lock:
            self.stalled += 1
            self.scores[score] += 1
            if not confirm and score < self.best_fast:
                return
            if score >= self.best_fast or not confirm:
                delta = score - self.walk_score
                if self.strategy.accepts(delta, self.progress(), rng):
                    self.uphill += delta > 0
                    self.walk, self.walk_score = candidate, score
                return
        with self.confirming:
            with self.lock:
                if self.done or score >= self.best_fast:  # another worker moved on meanwhile
                    return
            full, full_note = self.confirm(self.text(candidate))
            with self.lock:
                self.confirmations += 1
                better = full < self.best_score
                self.log(f'try {n}: {score} on the reduced image ({note}), {full} in the full image ({full_note}): '
                         + ('new best' if better else 'rejected'))
                if better:
                    self.best, self.best_score, self.best_fast = candidate, full, score
                    self.walk, self.walk_score = candidate, score
                    self.stalled = 0
                    if full == 0:
                        self.done, self.end = True, 'match'

    def remember(self, key, score, note, n):
        """--batch: try n, the first variant with the code key, scored score."""
        with self.lock:
            self.sieve.new += 1
            self.codes.setdefault(key, (score, note, n))

    def known(self, key):
        """--batch: (score, note, try) of the first variant with the code key, or None."""
        with self.lock:
            return self.codes.get(key)

    def audited(self, n, score, known):
        """--batch: try n, whose code is known's, scored score anyway."""
        with self.lock:
            self.sieve.audits += 1
            if score != known[0]:
                self.sieve.hidden += 1
                self.log(f'batch audit: try {n} has the code of try {known[2]} ({known[0]}) but scores {score} on '
                         'the reduced image: a hidden change')

    def sieve_count(self, what):
        """--batch: counts one more variant in SieveStats field what."""
        with self.lock:
            setattr(self.sieve, what, getattr(self.sieve, what) + 1)


def _work(search, scorer, rng, tries, deadline):
    """One worker of a --fast search."""
    if search.fast_baseline is None:
        search.start(*scorer.score_text(search.text(search.original)))
    while deadline is None or time.time() < deadline:
        candidate, n = search.propose(rng, tries)
        if candidate is None:
            break
        score, note = scorer.score_text(search.text(candidate))
        search.offer(candidate, score, note, n, rng)


# ------------------------------------------------------ --batch: batch sieve
#
# Most variants of a function compile to code some earlier variant already
# had: a renamed local, a reordered pair of independent statements, a cast
# the compiler drops. Scoring each on the reduced image costs a compile and
# a link per variant; the batch sieve finds the repeats for a fraction of
# that. It writes K variants as renamed copies of the function, appended to
# its source file, into one batch translation unit, compiles that once, and
# links it once in place of the source's object with the reduced image's
# other objects (the copies take part in link-time code generation beside
# the same callees as the function itself, and keep the source's flags). Each
# copy's code is read from that image and keyed (code_key): its bytes, with
# every address field replaced by what it points to. A variant whose key was
# seen before takes the score of the variant that first had it, with no
# build; only one with new code goes on to the reduced image's score, as
# without --batch. Each copy starts with a #line naming the source and the
# line the function starts on, so __LINE__ (and __FILE__) in a copy give what
# they give in the function. A copy that does not compile fails its variant
# there and then; which copies do not compile is found by compiling the batch
# again with each copy named apart in its #line, and in halves when errors
# fall past the first failing copy (a broken copy can make the compiler report
# errors in the copies after it). A share of the repeats (audit) is still
# scored, to check that the copies' code follows the function's: a repeat that
# scores differently from its first variant is counted as hidden, and printed.

BATCH_ROUNDS = 8  # compiles of one batch at most: each drops the copies found not to compile
COPY_FILE = 'permute_batch_copy_'  # the #line name of a copy, when the copies are named apart
END_FILE = 'permute_batch_end'  # the #line name of what follows the last copy (end-of-file errors)
COPY_ERROR = re.compile(r'(%s(\d+)|%s)\((\d+)\)\s*:\s*((?:fatal )?error[^\n]*)' % (COPY_FILE, END_FILE))
ANY_ERROR = re.compile(r'\((\d+)\)\s*:\s*((?:fatal )?error[^\n]*)')
BATCH_AUDIT = 0.05  # the share of repeats that are scored anyway, to measure hidden changes
COPY_NAME = re.compile(r'__batch\d+|permute_batch_\d+')
COUNTER_NAME = re.compile(r'^(\$SG|\$L|\$T)\d+')  # names the compiler numbers per translation unit


class BatchFailed(Exception):
    """A batch that cannot be built as a whole: an error outside the copies, or a failed link."""


def _declarator(text, va):
    """(start, end): the text from the line after the marker of the function
    marked // @retail va to the opening brace of its body."""
    start, _ = find_body(text, va)
    markers = [m for m in re.finditer(r'^[ \t]*//[ \t]*@retail[ \t]+(0x[0-9a-fA-F]+)\b[^\n]*\n', text, re.M)
               if int(m.group(1), 16) == va and m.end() <= start]
    return markers[-1].end(), start - 1


def _line_directive(line, name):
    return '#line %d "%s"\n' % (line, name.replace('\\', '\\\\').replace('"', '\\"'))


def batch_copy(text, va, marked, body, j, static=False, origin=None):
    """(the definition of copy j of the function marked va in text, with body
    as its body, and its Marked, for build.tu_source). A function is renamed
    <name>__batch<j>. A method is defined on a struct permute_batch_<j>
    derived from its class, so the body sees the same members; static says
    the method is a static member. The copy keeps the original's address
    escape (see build.tu_source), so it keeps its calling convention. origin,
    if given, is the file name of a #line before the copy that gives its
    declarator the line the function's has in text, so __LINE__ in the copy
    is the function's own."""
    s, e = _declarator(text, va)
    line = text.count('\n', 0, s) + 1
    # the line breaks after a dropped inline stay, so the lines stay the function's
    declarator = re.sub(r'(?<![\w:])(?:inline|__inline|__forceinline)\s+', lambda m: '\n' * m.group(0).count('\n'),
                        text[s:e])
    member = marked.name.rpartition('::')[2]
    escape = marked.standard or marked.retail in build.outside_callees(read_rows(FUNCTIONS_CSV))
    if marked.kind == 'function':
        name = f'{member}__batch{j}'
        renamed, n = re.subn(r'(?<![\w:~])%s(\s*\()' % re.escape(member), name + r'\1', declarator, count=1)
        if not n:
            raise ValueError(f'cannot find {member} in its declarator')
        directive = _line_directive(line, origin) if origin is not None else ''
        return f'{directive}{renamed}{{{body}}}\n', dataclasses.replace(marked, name=name, retail=0, standard=escape)
    if marked.kind != 'method':
        raise ValueError(f'--batch cannot copy a {marked.kind}')
    cls = f'permute_batch_{j}'
    qualified = re.compile(r'(?<![\w:])(?:[A-Za-z_]\w*\s*::\s*)+%s(\s*\()' % re.escape(member))
    if not qualified.search(declarator):
        raise ValueError(f'cannot find {marked.name} in its declarator')
    declaration = ' '.join(qualified.sub(member + r'\1', declarator, count=1).split())
    defined = qualified.sub(f'{cls}::{member}' + r'\1', declarator, count=1)
    struct = f'struct {cls} : {marked.cls} {{ {"static " if static else ""}{declaration}; }};\n'
    if origin is not None:  # the struct takes the line before the declarator's
        struct = _line_directive(line - 1, origin) + struct
    return (f'{struct}{defined}{{{body}}}\n',
            dataclasses.replace(marked, name=f'{cls}::{member}', cls=cls, retail=0, standard=escape))


def _static_method(marked, context):
    """Whether the class of a method marked declares it static (read from the
    source and headers in context, a Context)."""
    member = marked.name.rpartition('::')[2]
    return bool(context and re.search(r'\bstatic\b[^;{}()]*\b%s\s*\(' % re.escape(member), context.text))


def code_key(img, symbol):
    """A key of the code at symbol in img (a reduced.Image) that two links
    give alike when, and only when, they built the same code: its bytes with
    every address field zeroed, then what each field points to, named by the
    symbol it falls in and the offset (an offset within the function itself
    for its own jumps and tables). Names the compiler numbers per translation
    unit (string literals, labels) and the copies' own names are kept apart
    from the number."""
    linkmap, image = img.linkmap, img.image
    start, end = linkmap.extent(symbol)
    code, masked = img.code(symbol)
    data = bytearray(code)
    for offset in masked:
        if 0 <= offset < len(data):
            data[offset] = 0

    def label(va):
        if start <= va < end:
            return f'+{va - start:x}'
        target = linkmap.symbol_at(va)
        if target is None:
            return '?'
        name = COUNTER_NAME.sub(r'\1', COPY_NAME.sub('COPY', target.name))
        return f'{name}+{va - target.va:x}'

    fields = [(f - start, 'r', label(rel_target(image, f))) for f in fields_within(img.relative, start, end)]
    fields += [(f - start, 'a', label(int.from_bytes(image.read(f, 4), 'little')))
               for f in fields_within(img.absolute, start, end)]
    return hashlib.sha1(bytes(data) + repr(sorted(fields)).encode()).hexdigest()


class BatchSieve:
    """--batch: builds batches of variants of one function in a FastScorer's
    scratch root and gives each variant's code key (see code_key), after that
    scorer has linked the reduced image once (its response file lists the
    objects the batch is linked with)."""

    def __init__(self, scorer, k, context=None):
        self.scorer, self.k = scorer, k
        self.root = scorer.root
        self.xdk = os.path.abspath(scorer.xdk or xdk_dir())
        marked = scorer.marked
        if marked.kind not in ('function', 'method'):
            raise SystemExit(f'--batch cannot copy {marked.name}, a {marked.kind}; run without --batch')
        self.static = marked.kind == 'method' and _static_method(marked, context)
        self.stem = os.path.splitext(os.path.basename(marked.path))[0]
        self.own = [m for m in build.marked_sources(self.root) if m.path == marked.path]
        self.folder = os.path.join(self.root, 'build', 'batch')
        self.image = os.path.join(os.path.dirname(scorer.image), 'batch.img')
        self.inputs = None  # build.tu_inputs, read once
        self.errors = {}  # a copy that did not compile -> its first error
        self.batches = self.compiles = self.links = 0
        self.seconds = 0.0

    def keys(self, text, bodies, link=True):
        """The code key of the variant of text (the function's source file)
        with each of bodies as the function's body: None for one whose copy
        does not compile (its first error in self.errors), False for one
        whose code the batch image does not show, or when the compiler's
        errors outlast BATCH_ROUNDS. link False stops after the compile:
        True for each copy that compiles. Raises BatchFailed when the batch
        cannot be built as a whole."""
        started = time.time()
        os.makedirs(self.folder, exist_ok=True)
        if self.inputs is None:
            self.inputs = build.tu_inputs(self.root)
        alive = list(range(len(bodies)))
        keys = [None] * len(bodies)
        with build_lock.writer(os.path.join(self.root, 'build', '.writer.lock')) as lease:
            for _ in range(BATCH_ROUNDS):
                if not alive:
                    break
                source, copies = self._source(text, bodies, alive)
                output = self._compile(text, source, copies, lease)
                if output is None:
                    found = self._link(copies, lease) if link else dict.fromkeys(copies, True)
                    for j in alive:
                        keys[j] = found.get(j, False)
                    alive = []
                    break
                if len(alive) == 1:
                    bad = set(alive)
                    self.errors.setdefault(alive[0], _first_error(output))
                else:
                    bad = self._failing(text, bodies, alive, lease)
                if not bad:  # each half compiles alone: the rest go unkeyed (scored as without --batch)
                    break
                alive = [j for j in alive if j not in bad]
        for j in alive:
            keys[j] = False
        self.batches += 1
        self.seconds += time.time() - started
        return keys

    def _source(self, text, bodies, alive, apart=False):
        """(the batch source: text, then a copy per alive body, {copy: its
        Marked}). Each copy starts with a #line giving it the function's
        lines in the source's own name or, apart True, in a name of its own
        (COPY_FILE<j>, and END_FILE after the last copy), so that the
        compiler's errors name the copy they are in."""
        out, copies = [text if text.endswith('\n') else text + '\n'], {}
        origin = os.path.abspath(os.path.join(self.root, self.scorer.marked.path))  # as build.tu_source names it
        for j in alive:
            definition, copies[j] = batch_copy(text, self.scorer.va, self.scorer.marked, bodies[j], j, self.static,
                                               f'{COPY_FILE}{j}' if apart else origin)
            out.append(definition)
        if apart:
            out.append(_line_directive(1, END_FILE))
        return ''.join(out), copies

    def _failing(self, text, bodies, group, lease, output=None):
        """The copies in group (more than one, which do not compile together)
        that do not compile; the first error of each goes to self.errors.
        output is the compiler's output for group's copies named apart, when
        that was compiled already. Errors in one copy only are that copy's;
        errors past the first failing copy may come from it (a brace left
        open), so the group is split in two and each half compiled alone.
        Raises BatchFailed when the errors are outside every copy."""
        if output is None:
            source, copies = self._source(text, bodies, group, apart=True)
            output = self._compile(text, source, copies, lease)
            if output is None:
                raise BatchFailed('the batch compiles only with its copies named apart')
        named = {}
        for m in COPY_ERROR.finditer(output):
            named.setdefault(END_FILE if m.group(2) is None else int(m.group(2)), m.group(4).strip())
        if len(group) == 1:
            self.errors.setdefault(group[0], named.get(group[0]) or _first_error(output))
            return set(group)
        failing = [j for j in group if j in named]
        if not failing and END_FILE not in named:
            raise BatchFailed('the batch does not compile outside its copies')
        if len(failing) == 1 and END_FILE not in named:
            self.errors.setdefault(failing[0], named[failing[0]])
            return set(failing)
        bad = set()
        for part in (group[:len(group) // 2], group[len(group) // 2:]):
            source, copies = self._source(text, bodies, part, apart=True)
            out = self._compile(text, source, copies, lease)
            if out is not None:
                bad |= self._failing(text, bodies, part, lease, out)
        return bad

    def _compile(self, text, source, copies, lease):
        """Compiles the batch; None, or the compiler's output when it fails."""
        source_path = os.path.join(self.folder, f'{self.stem}_batch_source.cpp')
        tu_path = os.path.join(self.folder, f'{self.stem}_batch.cpp')
        with open(source_path, 'w', encoding='utf-8', newline='') as f:
            f.write(source)
        classes, polymorphic, outside = self.inputs
        name = os.path.basename(self.scorer.marked.path)
        with open(os.path.join(self.root, 'config', 'files.json'), encoding='utf-8') as f:
            flags = build.file_flags(text, name, json.load(f))
        marked = self.own + [copies[j] for j in sorted(copies)]
        tu = build.tu_source(os.path.abspath(source_path), marked, self.stem, classes, polymorphic, outside,
                             keep_results='/GL-' in flags)
        # one function the link is told to keep (/INCLUDE), which keeps every copy's stand-in
        first = len(self.own)
        calls = ' '.join(f'standin_{self.stem}_{first + n}();' for n in range(len(copies)))
        tu += f'extern "C" void __cdecl permute_batch_{self.stem}(void) {{ {calls} }}\n'
        with open(tu_path, 'w', encoding='utf-8', newline='') as f:
            f.write(tu)
        obj = os.path.join(self.folder, f'{self.stem}_batch.obj')
        includes = ['/I', os.path.join(self.root, 'include'), '/I', os.path.join(self.root, 'src')]
        self.compiles += 1
        # the last batch's object must not pass for this one's (a compiler that exits 0 without writing)
        build._remove(obj)
        try:
            build.run_tool('CL.Exe', ['/c', *build.compile_flags(build.source_flags(flags)), *includes, tu_path,
                                      '/Fo' + obj], self.root, self.xdk, lease=lease, compiler_output=obj)
        except SystemExit as exc:
            build._remove(obj)
            return str(exc) or 'CL.Exe failed'
        if not build.object_file_ok(obj):
            raise BatchFailed('the compiler wrote no whole batch object')
        return None

    def _link(self, copies, lease):
        """Links the batch in place of the source's object; {copy: its code key}."""
        out = os.path.join(self.root, 'build')
        with open(os.path.join(out, f'link_{build.REDUCED_NAME}.rsp'), encoding='utf-8') as f:
            lines = f.read().splitlines()
        target = f'"{build.tool_arg(os.path.join(out, "obj", self.stem + ".obj"))}"'
        if target not in lines:
            raise BatchFailed('the reduced image was not linked from the source\'s object')
        batch_obj = os.path.join(self.folder, f'{self.stem}_batch.obj')
        lines[lines.index(target)] = f'"{build.tool_arg(batch_obj)}"'
        lines.append(f'/INCLUDE:_permute_batch_{self.stem}')
        response = os.path.join(self.folder, 'link_batch.rsp')
        with open(response, 'w', encoding='utf-8') as f:
            f.write(''.join(line + '\n' for line in lines))
        os.makedirs(os.path.dirname(self.image), exist_ok=True)
        d3d = build.d3d_objects(self.root, self.xdk, lease=lease)
        self.links += 1
        try:
            # /OPT:NOICF: identical copies stay apart, each under its own name, where the linker would fold
            # them into one body and drop the others' names from the map
            build.run_tool('Link.Exe', build.link_arguments(self.image, response, d3d,
                                                            ['/FORCE:UNRESOLVED', '/OPT:NOICF']),
                           self.root, self.xdk, lease=lease)
        except SystemExit as exc:
            raise BatchFailed(f'the batch does not link: {str(exc)[-300:]}') from None
        img = Image(LinkMap.read(os.path.splitext(self.image)[0] + '.map'), Pe(self.image))
        found = {}
        for j, m in copies.items():
            symbols = img.linkmap.find(m.name)
            if symbols:
                found[j] = code_key(img, symbols[0])
        return found


def _first_error(output):
    """The first error in a compiler's output, or its end."""
    m = ANY_ERROR.search(output)
    return m.group(2).strip() if m else output[-300:]


@dataclass
class SieveStats:
    """What --batch did: variants with new code (scored on the reduced image),
    repeats (given their first variant's score, with no build), variants whose
    copy did not compile, audits (repeats scored anyway) and the hidden
    changes among them, variants the batch gave no key (scored as without
    --batch), batches built, and the seconds spent building them."""
    new: int = 0
    repeats: int = 0
    failed: int = 0
    audits: int = 0
    hidden: int = 0
    unkeyed: int = 0
    batches: int = 0
    seconds: float = 0.0


def _work_batch(search, scorer, sieve, rng, tries, deadline, audit=BATCH_AUDIT):
    """One worker of a --fast --batch search: proposes sieve.k variants at a
    time, keys them in one batch, gives each repeat the score of the code's
    first variant, and scores the rest on the reduced image (scorer)."""
    if search.fast_baseline is None or not os.path.exists(
            os.path.join(scorer.root, 'build', f'link_{build.REDUCED_NAME}.rsp')):
        # the batch links with the objects of this scorer's reduced image, so it must have linked one
        score, note = scorer.score_text(search.text(search.original))
        if search.fast_baseline is None:
            search.start(score, note)
    original_keyed = False
    while deadline is None or time.time() < deadline:
        batch = []
        while len(batch) < sieve.k:
            candidate, n = search.propose(rng, tries)
            if candidate is None:
                break
            batch.append((candidate, n))
        if not batch:
            break
        bodies = [c for c, _ in batch] + ([] if original_keyed else [search.original])
        try:
            keys = sieve.keys(search.text(search.original), bodies)
        except (BatchFailed, ValueError) as exc:  # ValueError: batch_copy cannot copy the function
            search.log(f'batch: {exc}; scoring its variants one by one')
            keys = [False] * len(bodies)
        if not original_keyed:
            original_keyed = True
            key = keys.pop()
            if not key:
                search.log('batch: the batch image holds no code for the original\'s copy; scoring every variant '
                           'one by one')
                for candidate, n in batch:
                    search.offer(candidate, *scorer.score_text(search.text(candidate)), n, rng)
                return _work(search, scorer, rng, tries, deadline)
            with search.lock:
                search.codes.setdefault(key, (search.fast_baseline, 'the original', 0))
        for (candidate, n), key in zip(batch, keys):
            if search.done or (deadline is not None and time.time() >= deadline):
                break  # a match, or the time is up: the rest of the batch is not scored
            if key is None:
                search.sieve_count('failed')
                search.offer(candidate, WORST, 'its copy does not compile', n, rng)
                continue
            known = search.known(key) if key else None
            if known is not None and rng.random() >= audit:
                search.sieve_count('repeats')
                search.offer(candidate, known[0], f'the code of try {known[2]}: {known[1]}', n, rng, confirm=False)
                continue
            score, note = scorer.score_text(search.text(candidate))
            if known is not None:
                search.audited(n, score, known)
            elif key:
                search.remember(key, score, note, n)
            else:
                search.sieve_count('unkeyed')
            search.offer(candidate, score, note, n, rng)
        with search.lock:
            search.sieve.batches, search.sieve.seconds = (search.sieve.batches + 1,
                                                          search.sieve.seconds + sieve.seconds)
            sieve.seconds = 0.0


def check_mutations(va, per=8, seed=0, k=64, scratch=None, log=print):
    """--check-mutations: draws up to per distinct single-mutation variants of
    the function for each mutation (MUTATIONS and TYPED_MUTATIONS), compiles
    them as batch copies (see BatchSieve; no link), and returns {mutation's
    name: (variants made, variants that do not compile, the first error and
    the variant's changed lines)}. A mutation that often makes text that does
    not compile wastes builds, and its failures point at a bug in it."""
    own = scratch is None
    scratch = scratch or new_scratch()
    try:
        root = os.path.join(scratch, 'check')
        os.makedirs(root, exist_ok=True)
        prepare_scratch(root)
        scorer = FastScorer(va, root, os.path.join(ROOT, 'build', 'permute', f'{va:08x}', 'check', 'reduced.img'))
        with open(os.path.join(ROOT, scorer.marked.path), encoding='utf-8', newline='') as f:
            original = f.read()
        start, end = find_body(original, va)
        body = original[start:end]
        context = function_context(original, start, root)
        sieve = BatchSieve(scorer, k, context)
        rng = random.Random(seed)
        drawn = []
        for mut in MUTATIONS + TYPED_MUTATIONS:
            found = set()
            for _ in range(per * 8):
                out = mutate(body, rng, 1, [mut], context)
                if out is not None and out != body:
                    found.add(out)
                if len(found) >= per:
                    break
            drawn += [(mut.__name__, v) for v in sorted(found)]
        log(f'{len(drawn)} single-mutation variants of {va:#x}, compiled {k} at a time')
        results = {}
        for at in range(0, len(drawn), k):
            chunk = drawn[at:at + k]
            sieve.errors = {}
            keys = sieve.keys(original, [v for _, v in chunk], link=False)
            for j, ((name, variant), key) in enumerate(zip(chunk, keys)):
                made, failed, example = results.get(name, (0, 0, None))
                if key is None and example is None:
                    changed = [l.strip() for l in difflib.unified_diff(body.split('\n'), variant.split('\n'), n=0,
                                                                       lineterm='')
                               if l[:1] in '+-' and l[:3] not in ('+++', '---')]
                    example = (sieve.errors.get(j, ''), changed[:4])
                results[name] = (made + 1, failed + (key is None), example)
        return results
    finally:
        shutil.rmtree(os.path.join(ROOT, 'build', 'permute', f'{va:08x}'), ignore_errors=True)
        if own:
            shutil.rmtree(scratch, ignore_errors=True)


def _fast_baseline_check(va, fast_baseline, baseline, allow_mismatch=False, log=print):
    """--fast may only search when its reduced image scores the original the
    same as the full image; otherwise it would optimise the wrong score.
    allow_mismatch searches anyway, for a draft too far from retail for a plain
    full search; every improvement is still confirmed by a full build."""
    if fast_baseline != baseline:
        if not allow_mismatch:
            raise SystemExit(
                f'the reduced image scores the original {fast_baseline} differing instructions, the full image '
                f'{baseline}: --fast cannot search this function. Run without --fast: python tools/permute.py {va:#x}')
        log(f'warning: the reduced image scores the original {fast_baseline}, the full image {baseline}; '
            'searching the reduced score anyway (--allow-mismatch), each improvement confirmed by a full build')


def context_units(context, rows, marked, depth=None):
    """The sources a reduced image adds for each context function: its own
    units (reduced_units), so a search can reproduce a function that only
    builds as retail does beside its callers or siblings."""
    units = set()
    for va in context:
        units |= reduced_units(va, rows, marked, depth)
    return units


def run_fast(va, tries=None, seed=0, time_limit=None, scratch=None, log=print, jobs=1, depth=None, anneal=False,
             context=(), allow_mismatch=False, batch=None, audit=BATCH_AUDIT):
    """The --fast search with jobs workers, each scoring on its own scratch root
    with its own seed (seed, seed + 1, ...), and one more root for the full
    builds: first the original's, whose map gives the library objects the
    reduced images take in, then those that confirm. tries None: 200, or no
    limit with a time limit, which starts after that first build. The images
    are linked in build/permute/<va>/ of the repository, one folder per root,
    as .img files (see build.build). anneal: the Anneal walk, with
    TYPED_MUTATIONS besides MUTATIONS. context: other functions whose units
    each reduced image also builds, for a function whose own units build
    differently from the full image. batch: the batch sieve, with batches of
    that many variants (see BatchSieve); audit is the share of its repeats
    scored anyway."""
    if tries is None:
        tries = DEFAULT_TRIES if time_limit is None else float('inf')
    own = scratch is None
    scratch = scratch or new_scratch()
    images = os.path.join(ROOT, 'build', 'permute', f'{va:08x}')
    try:
        names = ['full', *(f'fast{k}' for k in range(jobs))]
        roots = [os.path.join(scratch, name) for name in names]
        for root in roots:
            os.makedirs(root, exist_ok=True)
            prepare_scratch(root)
        full = Scorer(va, roots[0], image=os.path.join(images, 'full', 'halo2.img'))
        scorers = [FastScorer(va, root, os.path.join(images, name, 'reduced.img'), depth=depth)
                   for name, root in zip(names[1:], roots[1:])]
        if context:
            marked = build.marked_sources(full.root) + build.stub_sources(full.root)
            extra = context_units(context, full.rows, marked, depth)
            for scorer in scorers:
                scorer.units |= extra
        with open(os.path.join(ROOT, full.marked.path), encoding='utf-8', newline='') as f:
            original = f.read()
        start, end = find_body(original, va)
        t0 = time.time()
        baseline, note = full.score_text(original)
        log(f'baseline: {baseline} differing instructions in the full image ({note}; {time.time() - t0:.0f}s)')
        map_path = os.path.splitext(full.image)[0] + '.map'
        if baseline < WORST and os.path.exists(map_path):
            linkmap, image = LinkMap.read(map_path), Pe(full.image)
            symbol = check.resolve(linkmap, full.marked,
                                   check.StandinCalls(linkmap, image, build.marked_sources(full.root)))
            include = library_symbols(linkmap)
            pinning = pinning_units(linkmap, image, [symbol], build.source_objects(full.root))
            for scorer in scorers:
                scorer.include = include
                scorer.units |= pinning
        fast_baseline, fast_note = scorers[0].score_text(original)
        _fast_baseline_check(va, fast_baseline, baseline, allow_mismatch, log)
        log(f'baseline: {fast_baseline} differing instructions on the reduced image ({fast_note})')
        log(f'reduced image: {len(scorers[0].units)} sources: ' + ', '.join(sorted(scorers[0].units)))
        walk = dict(strategy=Anneal(), mutations=MUTATIONS + TYPED_MUTATIONS,
                    context=function_context(original, start, full.root)) if anneal else {}
        search = FastSearch(original[:start], original[start:end], original[end:], full.score_text, baseline, log,
                            fast_baseline=fast_baseline, **walk)
        t0 = time.time()
        deadline = None if time_limit is None else t0 + time_limit
        if time_limit is not None:
            search.progress = lambda: (time.time() - t0) / time_limit
        elif tries != float('inf'):
            search.progress = lambda: search.tries / tries
        if batch:
            typed = function_context(original, start, full.root) if full.marked.kind == 'method' else None
            sieves = [BatchSieve(s, batch, typed) for s in scorers]
            work_items = [(_work_batch, (search, s, sieve, random.Random(seed + k), tries, deadline, audit))
                          for k, (s, sieve) in enumerate(zip(scorers, sieves))]
        else:
            work_items = [(_work, (search, s, random.Random(seed + k), tries, deadline)) for k, s in enumerate(scorers)]
        with ThreadPoolExecutor(jobs) as pool:
            work = [pool.submit(f, *a) for f, a in work_items]
            try:
                for w in work:
                    w.result()  # a worker's exception, or Ctrl-C, stops the others after their current try
            finally:
                search.done = True
        return Result(search.baseline, search.best_score, search.text(search.best), original, search.tries,
                      time.time() - t0, fast_baseline=search.fast_baseline, fast_best=search.best_fast,
                      confirmations=search.confirmations, end=search.end or 'time limit', uphill=search.uphill,
                      restarts=search.restarts, scores=dict(search.scores), sieve=search.sieve if batch else None)
    finally:
        shutil.rmtree(images, ignore_errors=True)
        if own:
            shutil.rmtree(scratch, ignore_errors=True)


def unmatched_callees(va, root=ROOT):
    """The decompiled functions va calls (config/functions.csv) whose code does
    not match retail yet. Under LTCG the registers a call passes its arguments
    in follow the callee's code, so while such a callee's differ from retail's,
    a caller can match retail's bytes and still pass it different arguments
    (two of them swapped, say). Stubs and library code are not decompiled.
    A recursive call to the function itself is not a blocker: once its own
    bytes match, its self-calls are already retail's."""
    rows = read_rows(FUNCTIONS_CSV)
    decompiled = {m.retail for m in build.marked_sources(root)}
    calls = [int(c, 16) for c in rows.get(va, {}).get('calls', '').split()]
    return [c for c in calls if c != va and c in decompiled and rows.get(c, {}).get('status') != 'matched']


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument('address', help='retail address of a function marked // @retail in src/')
    ap.add_argument('--tries', type=int, default=None,
                    help='default 200; with --fast and --time-limit, as many as the time allows')
    ap.add_argument('--seed', type=int, default=0)
    ap.add_argument('--time-limit', type=float, default=None, help='seconds')
    writes = ap.add_mutually_exclusive_group()
    writes.add_argument('--write', action='store_true', help='write a strictly better variant back to the source file')
    writes.add_argument('--write-only-match', action='store_true',
                        help='write the variant back only when a full build finds that it matches retail exactly, '
                             'and every decompiled function it calls matches too')
    ap.add_argument('--fast', action='store_true',
                    help='score on a reduced image; a full build confirms each improvement')
    ap.add_argument('--jobs', type=int, default=1, help='with --fast: scorers working in parallel')
    ap.add_argument('--depth', type=int, default=None,
                    help='with --fast: follow callees only this many levels (default: all)')
    ap.add_argument('--context', action='append', default=[], metavar='VA',
                    help='with --fast: another function whose units the reduced image also builds (repeatable)')
    ap.add_argument('--allow-mismatch', action='store_true',
                    help='with --fast: search even when the reduced image scores the original differently, '
                         'confirming each improvement with a full build')
    ap.add_argument('--anneal', action='store_true',
                    help='with --fast: simulated annealing with restarts, and the typed mutations too')
    ap.add_argument('--batch', type=int, default=None, metavar='K',
                    help='with --fast: the batch sieve: build K variants at a time as renamed copies in one compile '
                         'and link, and score on the reduced image only those whose code is new')
    ap.add_argument('--check-mutations', action='store_true',
                    help='compile a few single-mutation variants of the function for every mutation, in batches, '
                         'and print how many of each do not compile (no search)')
    ap.add_argument('--audit', type=float, default=BATCH_AUDIT, metavar='SHARE',
                    help=f'with --batch: the share of repeats scored anyway (default {BATCH_AUDIT})')
    args = ap.parse_args()
    if args.jobs < 1 or (args.jobs > 1 and not args.fast):
        ap.error('--jobs takes a positive count, and needs --fast')
    if args.depth is not None and (args.depth < 0 or not args.fast):
        ap.error('--depth takes a count of levels, and needs --fast')
    if args.anneal and not args.fast:
        ap.error('--anneal needs --fast')
    if args.context and not args.fast:
        ap.error('--context needs --fast')
    if args.allow_mismatch and not args.fast:
        ap.error('--allow-mismatch needs --fast')
    if args.batch is not None and (args.batch < 1 or not (args.fast or args.check_mutations)):
        ap.error('--batch takes a positive count of variants, and needs --fast')
    if not 0 <= args.audit <= 1:
        ap.error('--audit takes a share from 0 to 1')
    va = check.parse_addresses([args.address]).pop()
    context = tuple(check.parse_addresses(args.context))
    if args.check_mutations:
        results = check_mutations(va, seed=args.seed, k=args.batch or 64)
        for name, (made, failed, example) in sorted(results.items(), key=lambda r: (-r[1][1], r[0])):
            print(f'{name:28} {made:3} variants, {failed:3} do not compile'
                  + (f': {example[0]}' if example else ''))
            for line in (example[1] if example else []):
                print(f'{"":32}{line}')
        sys.exit(0)
    # progress is watched while a run is in flight, so flush each line as it is
    # printed: redirected output would otherwise arrive only when the run ends
    log = functools.partial(print, flush=True)
    if args.fast:
        result = run_fast(va, args.tries, args.seed, args.time_limit, jobs=args.jobs, depth=args.depth,
                          anneal=args.anneal, context=context, allow_mismatch=args.allow_mismatch, log=log,
                          batch=args.batch, audit=args.audit)
    else:
        result = run(va, DEFAULT_TRIES if args.tries is None else args.tries, args.seed, args.time_limit, log=log)
    rate = result.tries / result.seconds if result.seconds else 0
    if args.fast:
        print(f'{result.tries} tries in {result.seconds:.1f}s ({rate:.2f} tries/s); reduced image: best '
              f'{result.fast_best} (baseline {result.fast_baseline}); full image: best {result.best} '
              f'(baseline {result.baseline}), {result.confirmations} confirming builds'
              + (' MATCH' if result.best == 0 else ''))
        if result.sieve is not None:
            s = result.sieve
            print(f'batch sieve: {s.batches} batches in {s.seconds:.1f}s; {s.new} variants with new code scored, '
                  f'{s.repeats} repeats given their code\'s score, {s.failed} copies did not compile, {s.unkeyed} '
                  f'unkeyed; {s.audits} repeats audited, {s.hidden} hidden changes')
        if args.anneal:
            scores = ', '.join(f'{"failed" if s == WORST else s}: {n}' for s, n in sorted((result.scores or {}).items()))
            print(f'annealing: ended by {result.end}; {result.uphill} worse variants taken, {result.restarts} restarts; '
                  f'variants by reduced-image score: {scores}')
    else:
        print(f'{result.tries} tries in {result.seconds:.1f}s ({rate:.2f} tries/s); '
              f'best score {result.best} (baseline {result.baseline})' + (' MATCH' if result.best == 0 else ''))
    # with --fast too, both scores come from full builds
    if result.best < result.baseline:
        diff = ''.join(difflib.unified_diff(result.original.splitlines(True), result.text.splitlines(True),
                                            'a/src', 'b/src'))
        print(diff)
        pending = unmatched_callees(va) if args.write_only_match and result.best == 0 else []
        if args.write or (args.write_only_match and result.best == 0 and not pending):
            marked = next(m for m in build.marked_sources() if m.retail == va)
            with open(os.path.join(ROOT, marked.path), 'w', encoding='utf-8', newline='') as f:
                f.write(result.text)
            print(f'wrote {marked.path}')
        elif pending:
            print('not written: it calls ' + ', '.join(f'{c:#x}' for c in pending) + ', which do not match retail '
                  'yet, so the match may pass them arguments in registers their retail code does not read; '
                  'check it by hand')
        elif args.write_only_match:
            print('not written: --write-only-match writes only a variant that matches retail')
    sys.exit(0)


if __name__ == '__main__':
    main()
