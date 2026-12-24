#!/usr/bin/env python3
"""port/compat/float_unit.py: a game file compiled so that its floats are rounded where the console rounds them.

    python3 port/compat/float_unit.py [--whole|--sse] clang++ ... -O2 -c -o FILE.o FILE.cpp   # port/probe.py's command
    python3 port/compat/float_unit.py --list FILE.ll [--whole]                                # what it makes of one file

The console's compiler keeps a float on the processor's old float unit (x87) for as long as it can, and there a value has
the precision of a double: it is rounded to a float only when it is stored. Neither a cast to float, nor a local variable
with a name, nor the return from a function rounds it. clang does what the C++ standard says and rounds at each of them,
so the last digit of a result can differ; and that digit decides on which side of a plane a point lies, or whether a body
at rest stays there.

What lies on the float unit follows rules that hold for every file, so this program applies them to clang's intermediate
form, between its optimiser and its code writer, and the game's source stays as it is:

- in a file the console builds without SSE arithmetic (its own line of flags says so, or --whole here) every step of float
  arithmetic is on the float unit, across branches and loops too;
- in the others only this is: the result of a root, a sine and their like, of a function that returns a float, of a
  conversion from a double or from an unsigned integer; what is worked out from such a value in the same stretch of code
  without a branch; and an expression that serves nothing but one of these, or a return;
- a value that has to outlive a call of another function is stored, and so rounded: behind the call it is read from there,
  and in every other stretch. A function defined in a class or marked inline is no call, its lines stand in the caller's;
- a field that a value read through another pointer was added to (field += *step) is read back from memory, but for the step
  right behind the store.

Divisions are done the console's way too: by a constant they are a multiplication by its inverse, and several by one number
are one division, of 1, and as many products, but not where whole numbers are divided by a whole number.

clang marks the arithmetic of the game's own lines with "contract", which compat/msvc.h switches on and which changes
nothing on a processor without fused steps; the vector calls of compat/xmmintrin.h do not have it: each of them is one
instruction on the console, rounded by itself. PORT_ROUNDED(x) in msvc.h rounds in any place: for the few lines where the
console did store a value early.

A function that returns a float returns the double instead. On an x86 both come back in the same register of the float
unit, so callers that know nothing of this, the port's C files among them, read the right float.

Without optimisation (-O0), for another purpose than an object, or with clang's checks of memory, which each of the two runs
would put in, the command runs as it is."""

import os
import re
import struct
import subprocess
import sys
import tempfile

NAME = r'%(?:"[^"]*"|[-\w$.]+)'
VALUE = r'(?:%s|[-+.\w]+)' % NAME
FLAG = r'(?:(?:nnan|ninf|nsz|arcp|contract|afn|reassoc|fast) )*'
LABEL = re.compile(r'^("[^"]*"|[-\w$.]+):')
DEFINE = re.compile(r'^define [^\n]*\{(?:[^\n]*)$')
TOKEN = re.compile(NAME)
BINARY = re.compile(r'^  (%s) = (fadd|fsub|fmul|fdiv) (%s)float (%s), (%s)(.*)$' % (NAME, FLAG, VALUE, VALUE))
NEGATE = re.compile(r'^  (%s) = (fneg) (%s)float (%s)(.*)$' % (NAME, FLAG, VALUE))
INTRINSIC = re.compile(r'^  (%s) = ((?:tail |notail )?call) (%s)float @llvm\.(fabs|sqrt|fmuladd)\.f32\((.*?)\)(.*)$' % (NAME, FLAG))
COMPARE = re.compile(r'^  (%s) = fcmp (%s)(\w+) float (%s), (%s)(.*)$' % (NAME, FLAG, VALUE, VALUE))
NARROW = re.compile(r'^  (%s) = fptrunc (%s)double (%s) to float(.*)$' % (NAME, FLAG, VALUE))
WIDEN = re.compile(r'^  (%s) = fpext (%s)float (%s) to double(.*)$' % (NAME, FLAG, VALUE))
FROM_INTEGER = re.compile(r'^  (%s) = (sitofp|uitofp) ((?:nneg )?)(i\d+) (%s) to float(.*)$' % (NAME, VALUE))
TO_INTEGER = re.compile(r'^  (%s) = (fptosi|fptoui) float (%s) to (i\d+)(.*)$' % (NAME, VALUE))
CALL = re.compile(r'^  (%s) = ((?:tail |notail |musttail )?call) ([^@%%(]*?)\bfloat ((?:@(?:"[^"]*"|[-\w$.]+)|%s)\(.*)$' %
                  (NAME, NAME))
RETURN = re.compile(r'^  ret float (%s)(.*)$' % VALUE)
PHI = re.compile(r'^  (%s) = phi (%s)float (\[.*\])(.*)$' % (NAME, FLAG))
CHOICE = re.compile(r'^  (%s) = select (%s)i1 (%s), float (%s), float (%s)(.*)$' % (NAME, FLAG, VALUE, VALUE, VALUE))
MERGED = re.compile(r'(?:^|\.)(?:storemerge|sink)\d*(?:\.|$)')
EDGE = re.compile(r'\[ (%s), (%s) \]' % (VALUE, NAME))
FLOAT_RESULT = re.compile(r'^((?:define|declare) [^@]*?)\bfloat (@(?:"[^"]*"|[-\w$.]+)\()')
ANY_CALL = re.compile(r'^  (?:%s = )?(?:tail |notail |musttail )?(?:call|invoke) ' % NAME)
CALLEE = re.compile(r'@("[^"]*"|[-\w$.]+)\(')
# these the console's compiler writes in place, or hands values over to on the float unit: nothing is stored for them
IN_PLACE = {"sqrt", "sin", "cos", "tan", "asin", "acos", "atan", "atan2", "fabs", "exp", "log", "log10", "pow", "fmod"}


def written_in_place(lines):
    """The functions of a file whose call the console's compiler replaces by their lines, so that nothing is stored for it:
    those defined in a class or marked inline that clang's first run left as calls, if they call no other themselves."""
    calls, name = {}, None
    for line in lines:
        if name is None:
            m = DEFINE.match(line) and " linkonce_odr " in line and CALLEE.search(line)
            if m:
                name = m.group(1).strip('"')
                calls[name] = set()
        elif line == "}":
            name = None
        elif ANY_CALL.match(line) and "@llvm." not in line and ' asm "", ' not in line:
            m = CALLEE.search(line)
            calls[name].add(m.group(1).strip('"') if m else None)
    # (compat/xmmintrin.h's functions for the two approximate reciprocals are one instruction on the console)
    found, more = IN_PLACE | set(re.findall(r"\?port_reciprocal(?:_root)?@@[^\"(]*", "\n".join(lines))), True
    while more:
        now = {n for n, called in calls.items() if n not in found and called <= found}
        found |= now
        more = bool(now)
    return found


def plain(name):
    return name[1:].strip('"')


class Function:
    """One function of the intermediate form: its lines, the stretch each lies in, and what defines and uses each value."""

    def __init__(self, lines, in_place=IN_PLACE):
        self.lines = lines
        self.stretch = []        # by line: the number of its basic block
        self.labels = {}
        self.stores = []         # by line: does it make the console store what lies on the float unit (a call)
        number = 0
        head = lines[0]
        for i, line in enumerate(lines):
            m = LABEL.match(line)
            if m and i:
                number += i > 1      # the first label belongs to the head
                self.labels[m.group(1).strip('"')] = number
            self.stretch.append(number)
            called = bool(ANY_CALL.match(line)) and "@llvm." not in line and ' asm "", ' not in line   # (PORT_ROUNDED's)
            if called:
                callee = CALLEE.search(line)
                called = not (callee and callee.group(1).strip('"') in in_place)
            self.stores.append(called)
        self.blocks = number + 1
        self.defined, self.uses = {}, {}
        self.arguments = set(TOKEN.findall(head[head.index("("):])) if "(" in head else set()
        self.steps = {}          # line -> (kind, match)
        for i, line in enumerate(lines[1:], 1):
            found = TOKEN.findall(line)
            m = re.match(r"  (%s) = " % NAME, line)
            if m:
                self.defined[m.group(1)] = i
                found = found[1:]
            for name in found:
                self.uses.setdefault(name, []).append(i)
            if "float" in line:
                for kind, form in (("binary", BINARY), ("negate", NEGATE), ("intrinsic", INTRINSIC), ("compare", COMPARE),
                                   ("narrow", NARROW), ("widen", WIDEN), ("from", FROM_INTEGER), ("to", TO_INTEGER),
                                   ("return", RETURN), ("phi", PHI), ("choice", CHOICE), ("call", CALL)):
                    m = form.match(line)
                    if m:
                        if kind == "call" and (" asm " in line or "@llvm." in line):
                            break
                        self.steps[i] = (kind, m)
                        break
        # A store that ends both arms of a branch clang moves behind the branch, and writes a phi for what each arm stores:
        # by the name it gives this one it is told from a variable of the source. It counts as a store in each arm.
        self.merged = {i for i, (kind, m) in self.steps.items() if kind == "phi" and MERGED.search(plain(m.group(1))) and
                       all(re.match("  store float ", lines[u]) for u in self.uses.get(m.group(1), ()))}

    def here(self, i, use):
        """Does line use read the value of line i in the stretch where it is made"""
        return use in self.merged or self.stretch[use] == self.stretch[i] and self.steps.get(use, ("",))[0] != "phi"

    def part(self):
        """Behind the branches that clang has folded: a step that serves nothing but a choice (select) stood in an arm of its
        own in the source. It gets a stretch of its own here, and with it what serves only it."""
        number = self.blocks
        for i in sorted(self.steps, reverse=True):
            kind, m = self.steps[i]
            if kind == "choice" or not self.of_the_source(i):
                continue
            uses = self.uses.get(m.group(1), ())
            if uses and all(self.steps.get(u, ("",))[0] == "choice" for u in uses):
                self.stretch[i] = number
                number += 1
            elif uses and len({self.stretch[u] for u in uses}) == 1 and self.stretch[uses[0]] >= self.blocks:
                self.stretch[i] = self.stretch[uses[0]]

    def ways(self):
        """By stretch: the stretches that lead to it."""
        ways = [set() for _ in range(self.blocks)]
        for i, line in enumerate(self.lines):
            if re.match(r"  (?:br|switch|indirectbr|invoke) ", line) or line.startswith("    i") or "to label" in line:
                for target in re.findall(r"label %(\"[^\"]*\"|[-\w$.]+)", line):
                    t = self.labels.get(target.strip('"'))
                    if t is not None:
                        ways[t].add(self.stretch[i])
        return ways

    def of_the_source(self, i):
        """Is line i arithmetic of the game's own lines (not of a vector call)"""
        kind, m = self.steps.get(i, (None, None))
        if kind == "negate":
            return True             # (clang does not mark a minus sign; no vector call is one)
        if kind == "binary":
            return "contract" in m.group(3)
        if kind == "intrinsic":
            return "contract" in m.group(3)      # (a fabs without it is a sign bit the source clears in memory)
        return False

    def operands(self, i):
        kind, m = self.steps[i]
        if kind in ("binary", "compare"):
            return [m.group(4), m.group(5)]
        if kind == "negate":
            return [m.group(4)]
        if kind == "intrinsic":
            return [re.sub(r"^float (?:\w+ )*(?=[%s\d.+-])" % "%", "", part.strip()) for part in m.group(5).split(",")]
        if kind in ("widen", "to"):
            return [m.group(3)]
        if kind == "return":
            return [m.group(1)]
        if kind == "choice":
            return [m.group(4), m.group(5)]
        return []


def held(function, whole):
    """The lines whose results lie on the float unit, unrounded; and of those, for a file with SSE, the ones that every
    line after them may read there (whole: None, lasting below says it by stretch)."""
    f, sources, on = function, set(), set()
    for i, (kind, m) in f.steps.items():
        if kind == "narrow":
            # a double from another stretch was stored there: where the source narrows it, it means the rounded number
            d = f.defined.get(m.group(3))
            if d is None or f.stretch[d] == f.stretch[i]:
                sources.add(i)
        elif kind == "call":
            sources.add(i)
        elif kind == "from":
            unsigned = m.group(2) == "uitofp" and not m.group(3) and m.group(4) == "i32"
            if whole or unsigned or m.group(4) == "i64":
                sources.add(i)
        elif kind == "intrinsic" and m.group(4) != "fmuladd" and f.of_the_source(i):
            sources.add(i)
        elif whole and (kind in ("phi", "choice") or f.of_the_source(i)):
            # (behind both arms' stores to one field the source reads the field)
            if kind not in ("phi", "choice") or "storemerge" not in plain(m.group(1)) or i in f.merged:
                on.add(i)
    on |= sources
    if whole:
        return on, None
    # A file with SSE: the console's compiler chooses by whole expressions. An expression is what is worked out for one
    # purpose: its inner results are used nowhere else. What is used elsewhere too, or in another stretch, is a variable.
    name_of = lambda i: f.steps[i][1].group(1)
    inside = lambda i: all(f.here(i, u) for u in f.uses.get(name_of(i), ()))
    once = lambda i: len(f.uses.get(name_of(i), ())) == 1 and inside(i)
    arithmetic = lambda i: f.of_the_source(i) and i not in sources
    kept = {i for i in sources if inside(i)}      # variables and results that stay on the float unit

    def expression(root):
        """(the lines of the expression that ends at line root, what kinds of value it starts from)"""
        lines, more = {root}, True
        while more:
            more = False
            for i in list(lines):
                for x in f.operands(i):
                    d = f.defined.get(x)
                    if d is not None and d not in lines and arithmetic(d) and f.stretch[d] == f.stretch[root] and \
                            all(u in lines for u in f.uses[x]):
                        lines.add(d)
                        more = True
        starts = set()
        for i in lines:
            for x in f.operands(i):
                d = f.defined.get(x)
                if d is None or d in lines:
                    continue
                if d in kept and f.stretch[d] == f.stretch[root] and reaches(f, d, i):
                    starts.add("fresh" if once(d) and d in sources else "float unit")
                elif arithmetic(d) or d in sources:
                    # a call's result that another call sent to memory is read from there like any other number
                    starts.add("memory" if d in kept else "sse")
        return lines, starts

    first, stored = (set(on), set(kept)), set()
    while True:
        on, kept = set(first[0]), first[1] - stored
        to_sse = set()
        for i in sorted(f.steps):
            kind = f.steps[i][0]
            if arithmetic(i) and not once(i):
                lines, starts = expression(i)
                if "fresh" in starts:
                    on.update(lines)
                    kept.update(k for k in lines if k != i or inside(i))
                else:
                    to_sse.update(uses_of(f, lines, kept))
            elif kind in ("widen", "return") or i in sources and kind == "intrinsic":
                # a function's result, and what a root or a sine is taken of, is worked out on the float unit in any case
                lines = [k for k in expression(i)[0] if k != i]
                on.update(lines)
                kept.update(lines)
                continue
            for x in f.operands(i) if not arithmetic(i) else ():
                # an expression that ends in a comparison or a conversion
                d = f.defined.get(x)
                if d is not None and arithmetic(d) and once(d):
                    settle(f, d, expression, on, kept, to_sse)
        for i, line in enumerate(f.lines):
            if i and (i not in f.steps or i in f.merged):
                # one that ends in a store, a call or a vector
                for x in set(TOKEN.findall(line)):
                    d = f.defined.get(x)
                    if d is not None and d in f.steps and arithmetic(d) and once(d):
                        settle(f, d, expression, on, kept, to_sse)
        # a variable of the float unit that any expression in SSE uses is stored where it is made, and read by all from there
        again = to_sse - stored
        if not again:
            return on, kept
        stored |= again


def uses_of(function, lines, kept):
    """The variables of the float unit that an expression starts from."""
    return {d for i in lines for d in (function.defined.get(x) for x in function.operands(i)) if d in kept and d not in lines}


def settle(function, root, expression, on, kept, to_sse):
    """An expression whose result is used once, outside of arithmetic: on the float unit if it starts from there and from no
    variable of SSE."""
    lines, starts = expression(root)
    if "fresh" in starts or "float unit" in starts and "sse" not in starts:
        on.update(lines)
        kept.update(lines)
    else:
        to_sse.update(uses_of(function, lines, kept))


def reaches(function, i, use):
    """Within one stretch: is the value of line i still on the float unit at line use"""
    f = function
    if not any(f.stores[i + 1:use]):
        return True
    # the console's compiler works a value that is used once out where it is used, behind the call
    return f.steps[i][0] != "call" and len(f.uses.get(f.steps[i][1].group(1), ())) == 1


def lasting(function, on):
    """For a whole file: by stretch, the values that are on the float unit as it begins, on every way there."""
    f = function
    before = [set() for _ in range(f.blocks)]
    after = [set() for _ in range(f.blocks)]
    ways = f.ways()
    made, wiped = [set() for _ in range(f.blocks)], [False] * f.blocks
    for i, line in enumerate(f.lines):
        b = f.stretch[i]
        if f.stores[i]:
            made[b].clear()
            wiped[b] = True
        if i in on:
            made[b].add(f.steps[i][1].group(1))
    every = set().union(*made) if made else set()
    for b in range(f.blocks):
        before[b] = set(every) if ways[b] else set()
        after[b] = made[b] | (set() if wiped[b] else before[b])
    changed = True
    while changed:
        changed = False
        for b in range(f.blocks):
            if not ways[b]:
                continue
            now = set.intersection(*(after[w] for w in ways[b]))
            if now != before[b]:
                before[b] = now
                out = made[b] | (set() if wiped[b] else now)
                if out != after[b]:
                    after[b] = out
                    changed = True
    return before, after


def read_back(function, on):
    """For a whole file: the values that go into the field they were worked out from, with a number that came through
    another pointer (field += *step). What the source does with the field afterwards reads it back from memory, rounded;
    only a step right behind the store finds the value still on the float unit. {name: (the line of the store, the line of
    that step or None)}"""
    f, found = function, {}

    def record(pointer):
        """the pointer that an address was worked out from"""
        while True:
            m = PLACE.match(f.lines[f.defined.get(pointer, 0)])
            if not m or m.group(1) != pointer:
                return pointer
            pointer = m.group(2)

    def loads(i):
        """the addresses that the expression of line i reads floats from"""
        for x in f.operands(i):
            d = f.defined.get(x)
            m = LOAD.match(f.lines[d]) if d is not None else None
            if m:
                yield m.group(1)
            elif d in f.steps and f.of_the_source(d) and f.stretch[d] == f.stretch[i]:
                yield from loads(d)

    for s, line in enumerate(f.lines):
        m = STORE.match(line)
        i = f.defined.get(m.group(1)) if m else None
        if i not in on or f.steps[i][0] != "binary" or f.stretch[i] != f.stretch[s]:
            continue
        read = list(loads(i))
        if m.group(2) not in read or all(record(p) == record(m.group(2)) for p in read):
            continue
        behind = [u for u in f.uses[m.group(1)] if u > s and f.stretch[u] == f.stretch[s]]
        near = behind and not any(f.stores[k] or f.lines[k].startswith("  store ") for k in range(s + 1, behind[0]))
        found[m.group(1)] = (s, behind[0] if near else None)
    return found


LOAD = re.compile(r"^  %s = load float, ptr ((?:%s|@(?:\"[^\"]*\"|[-\w$.]+)))," % (NAME, NAME))
PLACE = re.compile(r"^  (%s) = getelementptr [^,]*, ptr (%s)," % (NAME, NAME))
STORE = re.compile(r'^  store float (%s), ptr ((?:%s|@(?:"[^"]*"|[-\w$.]+))),' % (NAME, NAME))
DIVISION = re.compile(r"^  (%s) = fdiv (%s)(float|double) (%s), (%s)(.*)$" % (NAME, FLAG, VALUE, VALUE))


def number(text, kind):
    """The value of a constant of the intermediate form, or None."""
    try:
        if text.startswith("0x"):
            return struct.unpack(">d", bytes.fromhex(text[2:].rjust(16, "0")))[0]
        return float(text)
    except (ValueError, struct.error):
        return None


def written(value, kind):
    """A number as a constant of the intermediate form: a float's too has the digits of a double."""
    if kind == "float":
        value = struct.unpack("f", struct.pack("f", value))[0]
    return "0x" + struct.pack(">d", value).hex().upper()


def dominators(count, ways):
    """By stretch: the stretches that every way to it goes through."""
    every = set(range(count))
    over = [every if ways[b] else {b} for b in range(count)]
    over[0] = {0}
    changed = True
    while changed:
        changed = False
        for b in range(1, count):
            if ways[b]:
                now = set.intersection(*(over[w] for w in ways[b])) | {b}
                if now != over[b]:
                    over[b], changed = now, True
    return over


def divisions(lines):
    """The function's divisions as the console's compiler does them."""
    found = {}
    for i, line in enumerate(lines):
        m = DIVISION.match(line) if " = fdiv " in line else None
        if not m or "contract" not in m.group(2):
            continue
        divisor = number(m.group(5), m.group(3)) if not m.group(5).startswith("%") else None
        if divisor is not None:
            try:
                inverse = written(1.0 / divisor, m.group(3))
            except (ZeroDivisionError, OverflowError):
                continue
            lines[i] = "  %s = fmul %s%s %s, %s%s" % (m.group(1), m.group(2), m.group(3), m.group(4), inverse, m.group(6))
        elif m.group(5).startswith("%"):
            found.setdefault((m.group(5), m.group(3)), []).append((i, m))
    if not any(len(those) > 1 for those in found.values()):
        return lines
    f = Function(lines)
    # a whole number divided by a whole number stands by itself
    whole_number = lambda name: f.steps.get(f.defined.get(name), ("",))[0] == "from"
    found = {key: [(i, m) for i, m in those if not (whole_number(key[0]) and whole_number(m.group(4)))]
             for key, those in found.items()}
    over = dominators(f.blocks, f.ways())
    new = {}
    for (divisor, kind), those in found.items():
        heads = []               # (line, name) of the divisions of 1 that others can use
        for i, m in those:
            head = next((h for h in heads if h[0] < i and h[1] in over[f.stretch[i]]), None)
            if head is None:
                if any(k != i and f.stretch[i] in over[f.stretch[k]] and k > i for k, _ in those):
                    if number(m.group(4), kind) == 1.0:
                        heads.append((i, f.stretch[i], m.group(1)))
                        continue
                    name = '%%"%s.inverse"' % plain(m.group(1))
                    heads.append((i, f.stretch[i], name))
                    new[i] = ["  %s = fdiv %s%s %s, %s" % (name, m.group(2), kind, written(1.0, kind), divisor)]
                    head = heads[-1]
                else:
                    continue
            new.setdefault(i, []).append(
                "  %s = fmul %s%s %s, %s%s" % (m.group(1), m.group(2), kind, m.group(4), head[2], m.group(6)))
    out = []
    for i, line in enumerate(lines):
        out += new.get(i, [line])
    return out


def named(lines):
    """The function with names in the place of clang's bare numbers, which have to follow one another in the text."""
    lines = [re.sub(r"%(\d+)\b(?!\")", r"%n\1", line) for line in lines]
    head = lines[0]
    arguments = re.findall(r"%n(\d+)\b", head[head.index("("):])
    if len(lines) > 1 and not LABEL.match(lines[1]):
        # the first stretch has a number and no label
        lines.insert(1, "n%d:" % len(arguments))
    return [re.sub(r"^(\d+):", r"n\1:", line) for line in lines]


def rewrite(lines, whole, needed, in_place=IN_PLACE):
    """One function with the values that lie on the float unit in double."""
    if not any("float" in line or "fdiv" in line for line in lines):
        return lines, 0
    lines = divisions(named(lines))
    f = Function(lines, in_place)
    if not whole:
        f.part()
    on, kept = held(f, whole)
    result = FLOAT_RESULT.match(lines[0])
    if not on and not result:
        return lines, 0
    before, after = lasting(f, on) if whole else (None, None)
    back = read_back(f, on) if whole else {}
    short = set()                # values that do not last to all of their uses: other stretches read them from memory
    exact = set()                # values of which the double form of the rounded float is asked for
    number_of = {name: i for name, i in f.defined.items()}

    def unrounded(name):
        return '%"' + plain(name) + '.unrounded"'

    def widened(name):
        exact.add(name)
        return '%"' + plain(name) + '.exact"'

    def is_there(name, at):
        """whether the unrounded value of name can be read at line at"""
        i = number_of.get(name)
        if i is None or i not in on or name in back and at > back[name][0] and at != back[name][1]:
            return False
        if f.stretch[i] == f.stretch[at] and i < at:
            return reaches(f, i, at)
        return whole and name not in short and name in before[f.stretch[at]] and not any(
            f.stores[k] for k in range(first[f.stretch[at]], at))

    def leaves(name, b):
        """whether the unrounded value of name can be read at the end of stretch b"""
        return number_of.get(name) in on and name in after[b] and name not in back and (
            name not in short or f.stretch[number_of[name]] == b)

    def wide(name, at):
        if not name.startswith("%"):
            return name
        return unrounded(name) if is_there(name, at) else widened(name)

    first = {}
    for i, b in enumerate(f.stretch):
        first.setdefault(b, i)
    for i in on if whole else ():
        name = f.steps[i][1].group(1)
        for u in f.uses.get(name, ()):
            if f.steps.get(u, ("",))[0] == "phi":
                there = all(leaves(name, f.labels.get(plain(way), 0)) for x, way in EDGE.findall(f.lines[u]) if x == name)
            else:
                there = f.stretch[u] == f.stretch[i] or is_there(name, u)
            if not there:
                short.add(name)
    if not whole:
        # a variable of SSE is stored, and read again rounded; the inner results of an expression are read where they are
        old = is_there
        is_there = lambda name, at: old(name, at) and (number_of[name] in kept or len(f.uses.get(name, ())) == 1)
    out, changed = [None] * len(lines), 0
    for i, line in enumerate(lines):
        kind, m = f.steps.get(i, (None, None))
        new = [line]
        if i == 0 and result:
            new = [FLOAT_RESULT.sub(r"\1double \2", line)]
        elif kind == "return":
            new = ["  ret double %s%s" % (wide(m.group(1), i), m.group(2))]
        elif i in on:
            name, value = m.group(1), None
            if kind == "narrow":
                value = "bitcast double %s to double" % m.group(3)
            elif kind == "call":
                if m.group(2).startswith("musttail"):
                    # nothing may stand between this call and the return
                    new = ["  %s = %s %sdouble %s" % (unrounded(name), m.group(2), m.group(3), m.group(4))]
                    out[i] = new
                    continue
                value = "%s %sdouble %s" % (m.group(2), m.group(3), m.group(4))
            elif kind == "from":
                value = "%s %s%s %s to double%s" % (m.group(2), m.group(3), m.group(4), m.group(5), m.group(6))
            elif kind == "binary":
                value = "%s %sdouble %s, %s%s" % (m.group(2), m.group(3), wide(m.group(4), i), wide(m.group(5), i), m.group(6))
            elif kind == "negate":
                value = "fneg %sdouble %s%s" % (m.group(3), wide(m.group(4), i), m.group(5))
            elif kind == "intrinsic":
                needed.add(m.group(4))
                value = "%s %sdouble @llvm.%s.f64(%s)%s" % (
                    m.group(2), m.group(3), m.group(4), ", ".join("double " + wide(x, i) for x in f.operands(i)), m.group(6))
            elif kind == "choice":
                value = "select %si1 %s, double %s, double %s%s" % (
                    m.group(2), m.group(3), wide(m.group(4), i), wide(m.group(5), i), m.group(6))
            elif kind == "phi":
                ways = []
                for x, label in EDGE.findall(m.group(3)):
                    b = f.labels.get(plain(label), 0)
                    if x.startswith("%"):
                        x = unrounded(x) if leaves(x, b) else widened(x)
                    ways.append("[ %s, %s ]" % (x, label))
                value = "phi %sdouble %s%s" % (m.group(2), ", ".join(ways), m.group(4))
            new = ["  %s = %s" % (unrounded(name), value), "  %s = fptrunc double %s to float" % (name, unrounded(name))]
            changed += 1
        elif kind == "compare" and any(is_there(x, i) for x in f.operands(i) if x.startswith("%")):
            new = ["  %s = fcmp %s%s double %s, %s%s" % (m.group(1), m.group(2), m.group(3), wide(m.group(4), i), wide(m.group(5), i),
                                                         m.group(6))]
        elif kind == "widen" and m.group(3).startswith("%") and is_there(m.group(3), i):
            new = ["  %s = bitcast double %s to double" % (m.group(1), unrounded(m.group(3)))]
        elif kind == "to" and m.group(3).startswith("%") and is_there(m.group(3), i):
            new = ["  %s = %s double %s to %s%s" % (m.group(1), m.group(2), unrounded(m.group(3)), m.group(4), m.group(5))]
        out[i] = new
    # the double form of a rounded value stands behind the value itself; behind the last phi of a stretch for a phi's
    behind = {}
    for name in sorted(exact):
        i = number_of.get(name)
        line = '  %s = fpext float %s to double' % ('%"' + plain(name) + '.exact"', name)
        if i is None:            # an argument: at the head of the first stretch
            i = 1 if len(lines) > 1 and LABEL.match(lines[1]) else 0
        behind.setdefault(i, []).append(line)
    text, late, waiting = [], [], False
    for i, new in enumerate(out):
        is_phi = " = phi " in lines[i]
        if waiting and not is_phi:
            text += late
            late, waiting = [], False
        if is_phi:
            text.append(new[0])
            late += new[1:] + behind.get(i, [])
            waiting = True
            continue
        text += new + behind.get(i, [])
    return text, changed


def convert(text, whole=False):
    """The intermediate form of one file. Returns the new text and how many results it now keeps unrounded."""
    lines, out, i, count, needed = text.split("\n"), [], 0, 0, set()
    in_place = written_in_place(lines)
    while i < len(lines):
        line = lines[i]
        if DEFINE.match(line):
            end = lines.index("}", i)
            body, changed = rewrite(lines[i:end], whole, needed, in_place)
            out += body
            count += changed
            i = end
            continue
        if line.startswith("declare") and "@llvm." not in line:
            line = FLOAT_RESULT.sub(r"\1double \2", line)
        out.append(line)
        i += 1
    text = "\n".join(out)
    for name in sorted(needed):
        if not re.search(r"^declare double @llvm\.%s\.f64\(" % name, text, re.M):
            text += "\ndeclare double @llvm.%s.f64(%s)\n" % (name, ", ".join(["double"] * (3 if name == "fmuladd" else 1)))
    return text, count


def free_to_inline(text):
    """What the first run was told to leave a call, the second may take in. A function that is marked inline and not to be
    taken in is so in the source, and stays so: other files call the copy that lies here."""
    kept = set(re.findall(r"^define linkonce_odr [^\n]*? #(\d+) ", text, re.M))
    other = {n: str(100000 + int(n)) for n in kept}      # a list of attributes that both kinds have is written twice

    def group(m):
        number, words = m.group(1), m.group(2)
        free = words if re.search(r" (?:naked|optnone) ", words) else words.replace(" noinline ", " ")
        if number not in kept:
            return "attributes #%s =%s" % (number, free)
        return "attributes #%s =%s\nattributes #%s =%s" % (number, words, other[number], free)

    text = re.sub(r"^(define (?!linkonce_odr )[^\n]*? #)(\d+) ", lambda m: m.group(1) + other.get(m.group(2), m.group(2)) + " ",
                  text, flags=re.M)
    return re.sub(r"^attributes #(\d+) =(.*)", group, text, flags=re.M)


FIRST_RUN = ("-inline-threshold=1000", "-inlinehint-threshold=1000", "-unroll-full-max-count=0", "-unroll-threshold=0",
             "-unroll-allow-partial=false", "-unroll-runtime=false", "-disable-vector-combine")
CHECKED = re.compile(r"-fsanitize=.*\b(?:address|memory|thread)\b")
CONSOLE_FLAGS = re.compile(r"^\s*//\s*@flags\s+(.+?)\s*$")
INCLUDED = re.compile(r'^#include "([^"]*/src/[^"/]+\.cpp)"', re.M)


def game_file(command):
    """The game's source file that a command compiles: the file itself, or the one that a file of port/link.py's includes."""
    for word in reversed(command):
        if word.endswith(".cpp") and not word.startswith("-") and os.path.isfile(word):
            if os.path.basename(os.path.dirname(os.path.abspath(word))) == "src":
                return word
            with open(word, errors="replace") as file:
                m = INCLUDED.search(file.read())
            path = os.path.join(os.path.dirname(word), m.group(1)) if m else ""
            return path if os.path.isfile(path) else None
    return None


def without_sse(source):
    """Whether the console's compiler had no leave to use SSE for the file: its own line of flags near the top says so."""
    with open(source, errors="replace") as file:
        for _, line in zip(range(30), file):
            m = CONSOLE_FLAGS.match(line)
            if m:
                return "/arch:SSE" not in m.group(1).split()
    return True


def main():
    words = sys.argv[1:]
    if words[:1] == ["--list"]:
        whole = "--whole" in words
        path = [w for w in words[1:] if w != "--whole"][0]
        with open(path, errors="surrogateescape") as file:
            text, count = convert(file.read(), whole)
        sys.stdout.write(text)
        print("%s: %d results" % (path, count), file=sys.stderr)
        return 0
    if words and words[0].startswith("-print-"):
        os.execvp("clang++", ["clang++"] + words)       # a question to clang, asked of the command's first word
    whole = None
    while words and words[0].startswith("--"):
        whole = True if words[0] == "--whole" else False if words[0] == "--sse" else whole
        words = words[1:]
    command = words
    if any(w.startswith("-fmacro-prefix-map") for w in command) and "-fno-file-reproducible" not in command:
        command.insert(1, "-fno-file-reproducible")     # (port/link.py asks for it where it sees clang's own name)
    source = game_file(command) if whole is None else command[-1]
    levels = [w for w in command if re.fullmatch(r"-O[\w]*", w)]
    if source is None or "-c" not in command or "-o" not in command or not levels or levels[-1] in ("-O0", "-O") or \
            "-emit-llvm" in command or any(CHECKED.match(w) for w in command):
        os.execvp(command[0], command)
    if whole is None:
        whole = without_sse(source)
    target = command[command.index("-o") + 1]
    folder = os.path.dirname(target) or "."
    handle, middle = tempfile.mkstemp(suffix=".ll", prefix=".float-unit-", dir=folder)
    os.close(handle)
    try:
        # The first run stops short of three things, which the second does when the roundings are settled. The optimiser's
        # own vectors would hide which steps are whose. A function it takes into its caller by itself would hand its result
        # over unrounded where the console's compiler made a call and a store: only what the source marks inline or defines
        # in a class is taken in. And a loop written out would show the same division several times.
        first = [w for w in command if w != "-c"]
        first[first.index("-o") + 1] = middle
        done = subprocess.run(first + ["-S", "-emit-llvm", "-fno-vectorize", "-fno-slp-vectorize", "-fno-unroll-loops",
                                       "-finline-hint-functions", "-fno-discard-value-names"] + [
            w for option in FIRST_RUN for w in ("-mllvm", option)])
        if done.returncode:
            return done.returncode
        with open(middle, errors="surrogateescape") as file:
            text = file.read()
        text, _ = convert(text, whole)
        text = free_to_inline(text)
        with open(middle, "w", errors="surrogateescape") as file:
            file.write(text)
        second, skip = [command[0]], False
        for word, after in zip(command[1:], command[2:] + [""]):
            if skip:
                skip = False
            elif word in ("-include", "-o", "-I", "-D", "-isystem", "-idirafter", "-x"):
                skip = True
            elif word == "-Xclang" and after.startswith(("-fno-wchar", "-fdefault-calling-conv")):
                skip = True
            elif word.startswith(("-I", "-D", "-std=", "-include")) or (not word.startswith("-") and os.path.exists(word) and
                                                                      word.endswith((".cpp", ".c", ".cc", ".ii"))):
                pass
            else:
                second.append(word)
        return subprocess.run(second + ["-x", "ir", middle, "-o", target]).returncode
    finally:
        if os.path.exists(middle):      # clang takes it away itself when the file does not compile
            os.unlink(middle)


if __name__ == "__main__":
    sys.exit(main())
