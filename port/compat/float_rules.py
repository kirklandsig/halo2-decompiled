"""port/compat/float_rules.py: which floats the console rounds, and where; float_unit.py compiles by it.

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
  without a branch; an expression that serves nothing but one of these, or a return; and a variable that nothing else reads
  in the stretch where it is made. A return ends its stretch, also where clang leads several to one place: each has its own
  value on the float unit, where a variable that is returned has one place in memory. Numbers read from memory for several
  uses, and parts of a function's own variable that it has written, are SSE's, but a variable of the float unit may start
  from them;
- a value waits on the float unit for its next use while nothing but the unit reads it. The unit is a stack. A value is
  stored instead, and so rounded, when a call of another function lies between, when SSE or a loop reads it, when one that
  was put there before it has to go first, used up or thrown away (of three that take turns the third is stored), or when
  two branches on its way have an arm that does without it. A variable that an arm works on in place (t *= x) lies at the
  bottom on every way and does not count, nor does an arm that gives the variable another value. A step right behind the
  store that begins with the value still finds it unrounded, and a sum of squares begins with the square of the value made
  last. A function defined in a class or marked inline is no call, its lines stand in the caller's;
- what is made of a call's result cannot wait on the unit while another call runs: it is stored;
- in a file with SSE a variable that the arms of a branch set is in memory where they meet, so each arm rounds what it sets;
  and behind a branch the float unit reads a field that the function has stored from memory, where a variable is SSE's;
- a choice between two floats, a step that one arm alone has, and the truth of a comparison that is kept or is one part of a
  condition, are branches on the console, though clang folds them: a stretch ends there;
- a float that becomes a byte or another unsigned number, (byte)(x * 255.0f), is worked out on the unit and cut off there;
  one that becomes a signed number is SSE's;
- a field that a value read through another pointer was added to (field += *step) is read back from memory, but for the step
  right behind the store; and so is, in each turn, a field that a loop adds up.

Divisions are done the console's way too: by a constant they are a multiplication by its inverse, and several by one number
are one division, of 1, and as many products, but not where whole numbers are divided by a whole number. The inverse is
worked out ahead of the first of them, also when that lies under a root. The product starts with what has to be worked out,
then takes the inverse, then parameters and constants. A divisor that the source writes out in each quotient,
instead of giving it a name, divides each time if what is divided has to be worked out too. A root, a sine or their like that is
asked for the same number again is worked out once; the number is a variable then, and one of SSE if it starts from there.

clang marks the arithmetic of the game's own lines with "contract", which compat/msvc.h switches on and which changes
nothing on a processor without fused steps; the vector calls of compat/xmmintrin.h do not have it: each of them is one
instruction on the console, rounded by itself. PORT_ROUNDED(x) in msvc.h rounds in any place: for the few lines where the
console did store a value early.

A function that returns a float returns the double instead. On an x86 both come back in the same register of the float
unit, so callers that know nothing of this, the port's C files among them, read the right float. But the console's linker
lets a function hand its float back in a register of SSE where it was worked out there or lay in memory, and then it is
rounded: for its callers it is a variable of SSE, and its returns are stores. A caller in another file cannot see which kind
a function is of, so float_returns.txt names these.

float_order.py puts sums of three products in the console's order, in files that the console builds with SSE. For that
clang's first run is two: up to its optimiser, and the optimiser."""

import collections
import os
import re
import struct
import subprocess
import sys
import tempfile

import float_order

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
# a whole number of which only the low byte is used: made a byte, or masked
LOW_BYTE = re.compile(r'^  %s = (?:trunc (?:nuw |nsw )*i32 %s to i8|and i32 %s, 255)(?:$|,| )' % (NAME, NAME, NAME))
TO_INTEGER = re.compile(r'^  (%s) = (fptosi|fptoui) float (%s) to (i\d+)(.*)$' % (NAME, VALUE))
CALL = re.compile(r'^  (%s) = ((?:tail |notail |musttail )?call) ([^@%%(]*?)\bfloat ((?:@(?:"[^"]*"|[-\w$.]+)|%s)\(.*)$' %
                  (NAME, NAME))
RETURN = re.compile(r'^  ret float (%s)(.*)$' % VALUE)
PHI = re.compile(r'^  (%s) = phi (%s)float (\[.*\])(.*)$' % (NAME, FLAG))
# a step that clang has taken out of an arm, and its choice of a number that changes nothing for the other arm: the names say so
ONE_ARM = {"mul": ("fmul", "1.000000e+00"), "div": ("fdiv", "1.000000e+00"), "add": ("fadd", "-0.000000e+00"),
           "sub": ("fsub", "0.000000e+00")}
STEP_OF_TWO = re.compile(r'^  (%s) = (fadd|fsub|fmul|fdiv) (%s)float (%s), (%s)$' % (NAME, FLAG, VALUE, VALUE))
CHOICE = re.compile(r'^  (%s) = select (%s)i1 (%s), float (%s), float (%s)(.*)$' % (NAME, FLAG, VALUE, VALUE, VALUE))
VARIABLE = re.compile(r"(?:\.\d+|^cond\d*)(?:\.i\d*)*$")
MERGED = re.compile(r'(?:^|\.)(?:storemerge|sink)\d*(?:\.|$)')
EDGES = re.compile(r'\[ ([^\[\]]*?), (%s) \]' % NAME)
EDGE = re.compile(r'\[ (%s), (%s) \]' % (VALUE, NAME))
LEADS = re.compile(r'^  br label %("[^"]*"|[-\w$.]+)')
FLOAT_RESULT = re.compile(r'^((?:define|declare) [^@]*?)\bfloat (@(?:"[^"]*"|[-\w$.]+)\()')
ANY_CALL = re.compile(r'^  (?:%s = )?(?:tail |notail |musttail )?(?:call|invoke) ' % NAME)
CALLEE = re.compile(r'@("[^"]*"|[-\w$.]+)\(')
DECORATED = re.compile(r'(?:\\01)?\?(\w+)@(?:(\w+)@)?@')
with open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "float_returns.txt")) as names:
    # the functions that hand their float back rounded, a class's as CLASS::FUNCTION
    ROUNDED_RESULTS = {line.strip() for line in names if line.strip() and not line.startswith("#")}
# these the console's compiler writes in place, or hands values over to on the float unit: nothing is stored for them
MATHEMATICAL = ("sqrt", "sin", "cos", "tan", "asin", "acos", "atan", "atan2", "fabs", "exp", "log", "log10", "pow", "fmod")
# (and by the names compat/math.h gives them, which clang writes as they are where it adds no underscore of its own)
IN_PLACE = {before + name for name in MATHEMATICAL for before in ("", "port_x87_", "\\01port_x87_", "\\01_port_x87_")}


def written_in_place(lines):
    """The functions of a file whose call the console's compiler replaces by their lines, so that nothing is stored for it:
    those defined in a class or marked inline that clang's first run left as calls, if they call no other themselves, but for
    those of float_returns.txt, which the console calls."""
    calls, name = {}, None
    for line in lines:
        if name is None:
            m = DEFINE.match(line) and " linkonce_odr " in line and not gives_rounded(line) and CALLEE.search(line)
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


def gives_rounded(line):
    """Whether the function that a line calls or defines hands its float back rounded, in a register of SSE"""
    callee = CALLEE.search(line)
    name = DECORATED.match(callee.group(1).strip('"')) if callee else None
    return bool(name) and "::".join(filter(None, (name.group(2), name.group(1)))) in ROUNDED_RESULTS


def plain(name):
    return name[1:].strip('"')


class Function:
    """One function of the intermediate form: its lines, the stretch each lies in, and what defines and uses each value."""

    def __init__(self, lines, in_place=IN_PLACE, divisors=(), whole=True):
        self.lines = lines
        self.divisors = divisors     # variables of the source of which one inverse serves several divisions
        self.asked = ()              # and those of which a root or a sine was taken twice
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
        self.blocks, self.place, self.whole = number + 1, list(self.stretch), whole
        self.forks = {self.stretch[i] for i, line in enumerate(lines) if line.startswith(("  br i1 ", "  switch "))}
        self.defined, self.uses, self.known = {}, {}, {}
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
        # by float_returns.txt: whether this function's own result is rounded, and the calls whose result comes back so
        self.rounds_result = gives_rounded(head)
        self.rounded = {i for i, (kind, m) in self.steps.items() if kind == "call" and gives_rounded(lines[i])}
        # A store that ends both arms of a branch clang moves behind the branch, and writes a phi for what each arm stores:
        # by the name it gives this one it is told from a variable of the source. It counts as a store in each arm.
        self.merged = {i for i, (kind, m) in self.steps.items() if kind == "phi" and MERGED.search(plain(m.group(1))) and
                       all(re.match("  store float ", lines[u]) for u in self.uses.get(m.group(1), ()))}

    def reads(self, i):
        """The lines that use the value of line i."""
        m = RESULT.match(self.lines[i])
        return self.uses.get(m.group(1), []) if m else []

    def here(self, i, use):
        """Does line use read the value of line i in the stretch where it is made"""
        kind = self.steps.get(use, ("",))[0]
        if use in self.merged:
            # (the store stands in the arm that the value comes from; an arm with nothing else in it clang has folded away)
            name = RESULT.match(self.lines[i]).group(1)
            ways = [self.labels.get(plain(way), 0) for x, way in EDGE.findall(self.lines[use]) if x == name]
            return all(way == self.stretch[i] and way not in self.forks for way in ways)
        return self.stretch[use] == self.stretch[i] and kind != "phi" and (kind != "choice" or self.whole)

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

    def from_memory(self, i):
        """Does the value of line i start from a number that lies in memory (not in a parameter)"""
        seen, todo = {i}, [i]
        while todo:
            for name in TOKEN.findall(self.lines[todo.pop()])[1:]:
                d = self.defined.get(name)
                if d is None or d in seen:
                    continue
                if " = load " in self.lines[d]:
                    return True
                if d in self.steps or MATHS.match(self.lines[d]):
                    seen.add(d)
                    todo.append(d)
        return False

    def from_call(self, i):
        """Is the value of line i made of what a call has returned in the same stretch"""
        return any(self.steps[d][0] == "call" or len(self.uses[x]) == 1 and self.from_call(d)
                   for x in self.operands(i) for d in [self.defined.get(x)] if d in self.steps and self.stretch[d] == self.stretch[i])

    def sink(self):
        """A root, a sine or a step that one other stretch alone uses, once, the console works out there, a step only if a way
        leads past that stretch. clang leaves the call where it is."""
        for i in sorted(self.defined.values(), reverse=True):
            reads = self.reads(i)
            if len(reads) != 1 or self.stretch[reads[0]] == self.stretch[i] or not (
                    MATHS.match(self.lines[i]) or self.steps.get(i, ("call",))[0] not in
                    ("call", "phi", "choice", "compare", "to", "return")):
                continue
            to = self.stretch[reads[0]]
            if self.from_memory(i) and any(self.stores[k] or self.lines[k].startswith("  store ") for k in range(i, reads[0])):
                continue
            if self.steps.get(reads[0], ("",))[0] == "phi" or " = phi " in self.lines[reads[0]] or to >= self.blocks:
                continue
            if to not in self.loops(self.stretch[i], False) and (MATHS.match(self.lines[i]) or
                                                                 self.leads_past(self.stretch[i], to)):
                self.stretch[i] = to

    def leads_past(self, start, to):
        """Is there a way from stretch start to the function's end, or round to start again, without stretch to"""
        if (start, to, "past") not in self.known:
            after = {}
            for b, ways in enumerate(self.ways()):
                for way in ways:
                    after.setdefault(way, set()).add(b)
            seen, todo, past = {start, to}, [start], False
            while todo and not past:
                b = todo.pop()
                past = b not in after or start in after[b] and b != start
                todo += after.get(b, set()) - seen
                seen |= after.get(b, set())
            self.known[start, to, "past"] = past
        return self.known[start, to, "past"]

    def loops(self, outside, long=True):
        """The stretches that run again and again without stretch outside. long: not those that the console's compiler writes
        out, a loop with a few turns, as many each time."""
        if (outside, long) not in self.known:
            ways, found = self.ways(), set()
            for b in range(self.blocks):
                seen, todo = set(), [b]
                while todo:
                    for way in ways[todo.pop()] - seen - {outside}:
                        seen.add(way)
                        todo.append(way)
                if b in seen and not (long and any(self.stretch[i] in seen and TURNS.match(line)
                                                   for i, line in enumerate(self.lines))):
                    found.add(b)
            self.known[outside, long] = found
        return self.known[outside, long]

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

    def alive(self, i):
        """Where the value of line i is wanted beyond its own stretch: the stretches that begin with it, those at whose end it is
        wanted, and the ways (from, to) on which a phi takes it over."""
        name, ways, live, todo = RESULT.match(self.lines[i]).group(1), self.ways(), set(), []
        for u in self.reads(i):
            if self.steps.get(u, ("",))[0] == "phi":
                todo += [self.labels.get(plain(way), 0) for x, way in EDGE.findall(self.lines[u]) if x == name]
            elif self.stretch[u] < self.blocks and self.stretch[u] != self.stretch[i]:
                live.add(self.stretch[u])
                todo += ways[self.stretch[u]]
        ends = set()             # the stretches at whose end it is wanted
        while todo:
            b = todo.pop()
            if b not in ends:
                ends.add(b)
                if b != self.stretch[i]:
                    live.add(b)
                    todo += ways[b]
        given = {(b, self.stretch[u]) for u in self.reads(i) if self.steps.get(u, ("",))[0] == "phi"
                 for b in [self.labels.get(plain(way), 0) for x, way in EDGE.findall(self.lines[u]) if x == name]}
        return live, ends, given

    def dropped(self, i):
        """The ways on which the value of line i, on its way over branches to its uses, comes to a stretch that does not want
        it: there the float unit would have to throw it away. Not one that hands over another value of the same variable."""
        live, ends, given = self.alive(i)
        ways = self.ways()
        name = RESULT.match(self.lines[i]).group(1)
        anew = {self.labels.get(plain(way), 0) for u in self.reads(i) if self.steps.get(u, ("",))[0] == "phi"
                for x, way in EDGES.findall(self.lines[u]) if x != name}
        return [(b, to) for to in range(self.blocks) if to not in live and to not in anew
                for b in ways[to] if b in ends and (b, to) not in given]

    def outlives(self, i, k):
        """Is the value of line i still wanted somewhere when that of line k, which was there before it, has to go: at its last
        use, or thrown away"""
        (live, ends, given), (under, wanted, _), home = self.alive(i), self.alive(k), self.stretch[i]
        if any(to in live or (b, to) in given for b, to in self.dropped(k)):
            return True
        for b in ({home} | under) & ({home} | live) - wanted:
            uses = [u for u in self.reads(k) if self.stretch[u] == b and (u > i or b != home) and
                    self.steps.get(u, ("",))[0] != "phi"]
            if uses and (b in ends or any(u > max(uses) and self.stretch[u] == b and self.steps.get(u, ("",))[0] != "phi"
                                          for u in self.reads(i))):
                return True
        return False

    def of_the_source(self, i):
        """Is line i arithmetic of the game's own lines (not of a vector call)"""
        kind, m = self.steps.get(i, (None, None))
        if kind == "negate":
            return True             # (clang does not mark a minus sign; no vector call is one)
        if kind == "binary":
            # (of -(a * b) clang makes a product with one sign turned, by the minus sign's name and without the mark)
            return "contract" in m.group(3) or plain(m.group(1)).startswith("fneg")
        if kind == "intrinsic":
            return "contract" in m.group(3)      # (a fabs without it is a sign bit the source clears in memory)
        return False

    def cut_on_the_unit(self, i):
        """Is line i a float made an unsigned number, or a number of which only the low byte is used"""
        kind, m = self.steps[i]
        return kind == "to" and (m.group(2) == "fptoui" or bool(self.reads(i)) and all(
            LOW_BYTE.match(self.lines[u]) for u in self.reads(i)))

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
    """The lines whose results are worked out on the float unit; and of those, for a file with SSE, the ones that an
    expression in SSE beside them reads, so that they lie in memory (None for a whole file)."""
    f, sources, on = function, set(), set()
    for i, (kind, m) in f.steps.items():
        if kind == "narrow":
            # a double from another stretch was stored there: where the source narrows it, it means the rounded number
            d = f.defined.get(m.group(3))
            if d is None or f.stretch[d] == f.stretch[i]:
                sources.add(i)
        elif kind == "call" and i not in f.rounded:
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
    on, stored = (on | sources, None) if whole else Beside(f, sources).held()
    return on | f.rounded, stored        # (a rounded result comes as a double too, and in_memory() has it stored at once)


class Beside:
    """The float unit beside SSE. The console's compiler chooses by whole expressions. An expression is what is worked out for
    one purpose: its inner results are used nowhere else. What is used elsewhere too, or in another stretch, is a variable, and
    so is a number that is read from memory once for several uses."""

    def __init__(self, function, sources):
        self.f, self.sources = function, sources
        self.shared, self.kept = self.variables_in_memory()
        self.stored = set()      # what an expression in SSE reads: it lies in memory
        self.only = set()        # the variables that nothing but the float unit uses beside them

    def once(self, i):
        """an inner result of an expression"""
        reads, f = self.f.reads(i), self.f
        return len(reads) == 1 and f.here(i, reads[0]) and f.steps[i][1].group(1) not in f.divisors and \
            not self.put_away(i, reads[0])

    def put_away(self, i, use):
        """whether the value of line i is stored ahead of its use: it is made of what a call returned, and another call follows"""
        return any(self.f.stores[i + 1:use]) and self.f.from_call(i)

    def arithmetic(self, i):
        return (self.f.of_the_source(i) or self.f.steps.get(i, ("",))[0] == "from") and i not in self.sources

    def joined(self, i):
        """what a variable is behind the arms of a branch that set it (by its name: a number of its own behind it, or cond for a
        choice of the source. The others are fields that clang keeps out of memory)"""
        kind, m = self.f.steps.get(i, ("", None))
        return kind in ("phi", "choice") and i not in self.f.merged and VARIABLE.search(plain(m.group(1)))

    def reads_behind(self, i):
        """the uses of such a variable in the stretch that begins there"""
        f = self.f
        return [u for u in f.reads(i) if f.stretch[u] == f.stretch[i] + (f.steps[i][0] == "choice")]

    def variables_in_memory(self):
        """the loads that are variables of SSE, and the places on the stack that are"""
        f, shared = self.f, set()
        for i, line in enumerate(f.lines):
            m = LOADED.match(line)
            if m and len(f.uses.get(m.group(1), ())) > 1:
                place = f.lines[f.defined.get(m.group(2), 0)]
                reads = [u for u in f.uses[m.group(1)] if f.stretch[u] == f.stretch[i]]
                # What PORT_ROUNDED reads from the stack the float unit left there itself; and one of the game's own variables
                # the console reads again behind a store, where clang sees that the store went elsewhere.
                again = ("ptr @" in line or "ptr @" in place) and len(reads) > 1 and any(
                    f.lines[k].startswith("  store ") for k in range(i, reads[1]))
                if " = alloca " not in place and not again:
                    shared.add(i)
        # A part of a variable on the stack that is written and read is a variable of SSE; not so one that an assembly block
        # names.
        written_at, kept = {}, set()
        for i, line in enumerate(f.lines):
            m = STORE.match(line)
            if m and on_the_stack(f, m.group(2)):
                written_at.setdefault(m.group(2), i)
        for i, line in enumerate(f.lines):
            m = LOADED.match(line)
            if m and written_at.get(m.group(2), i) < i:
                shared.add(i)
                kept.add(m.group(2))
        return shared, kept

    def held(self):
        while True:
            self.on = self.sources | {i for i in self.only if self.joined(i)}
            # the results that the float unit has at hand, and those of them that an expression in SSE asks for
            self.unit, self.to_sse = (self.sources | self.only) - self.stored, set()
            self.settle_steps()
            self.settle_other_ends()
            # a variable of the float unit that an expression in SSE beside it uses is stored where it is made, and read from
            # there
            if self.to_sse - self.stored:
                self.stored |= self.to_sse
                continue
            more = self.variables_of_the_unit()
            if not more:
                return self.on - self.shared, self.stored
            self.only |= more

    def expression(self, root):
        """(the lines of the expression that ends at line root, what kinds of value it starts from)"""
        f = self.f
        lines, more = {root}, True
        while more:
            more = False
            for i in list(lines):
                for x in f.operands(i):
                    d = f.defined.get(x)
                    if d is not None and d not in lines and self.arithmetic(d) and f.stretch[d] == f.stretch[root] and \
                            all(u in lines for u in f.uses[x]) and not self.put_away(d, i):
                        lines.add(d)
                        more = True
        return lines, {self.start(d, i, root) for i in lines for d in map(f.defined.get, f.operands(i))
                       if d is not None and d not in lines}

    def start(self, d, i, root):
        """what kind of value line d gives to line i of the expression that ends at root, or None where that decides nothing"""
        f, here = self.f, self.f.stretch[d] == self.f.stretch[root]
        if d in self.unit and here:
            return "fresh" if d in self.sources and self.once(d) and reaches(f, d, i) else "float unit"
        if not here and self.reads_stored_field(i):
            return None
        if (self.arithmetic(d) or self.joined(d)) and d not in self.on:
            return "sse"
        # (what the float unit made or what lay in memory another stretch reads from there, as it does a parameter, but for a
        # loop)
        if (self.arithmetic(d) or d in self.sources or d in self.shared or d in f.rounded) and (
                here or f.stretch[root] in f.loops(f.stretch[d], False)):
            return "sse"
        return None

    def reads_stored_field(self, i):
        """whether line i works with a value of the float unit and a field that the function has stored: behind a branch the float
        unit reads that from memory"""
        f = self.f
        kind, m = f.steps.get(i, ("", None))
        return kind == "binary" and float_order.READS_FIELD in m.group(3) and any(
            f.defined.get(x) in self.unit for x in f.operands(i))

    def settle(self, i, ends):
        """An expression that ends at line i: on the float unit or in SSE."""
        f = self.f
        lines, starts = self.expression(i)
        if i in self.only or "fresh" in starts or not ends and "float unit" in starts and "sse" not in starts:
            self.on.update(lines)
            self.unit.update(lines - self.stored)
        else:
            self.to_sse.update(d for k in lines for d in map(f.defined.get, f.operands(k))
                               if d in self.unit and d not in lines and f.stretch[d] == f.stretch[i])

    def takes_from_the_unit(self, i):
        """Is line i a return, a root, a sine or their like, or a number cut to an unsigned one"""
        kind = self.f.steps[i][0]
        if kind == "return":
            return not self.f.rounds_result
        return kind == "widen" or kind == "intrinsic" and i in self.sources or self.f.cut_on_the_unit(i)

    def settle_steps(self):
        """the expressions that end in a variable, a comparison, a conversion, a return or a root"""
        f = self.f
        for i in sorted(f.steps):
            kind = f.steps[i][0]
            if self.arithmetic(i) and not self.once(i):
                self.settle(i, True)
            elif self.takes_from_the_unit(i):
                # what stands there is worked out on the float unit in any case, but for a variable of SSE
                operand = f.operands(i)[0]
                d = f.defined.get(operand)
                if kind == "widen" and operand in f.asked and d in f.steps and self.arithmetic(d) and "sse" in self.expression(d)[1]:
                    self.settle(d, False)
                    continue
                lines = self.expression(i)[0] - {i}
                self.on |= lines
                self.unit |= lines - self.stored
                continue
            for x in f.operands(i) if not self.arithmetic(i) else ():
                d = f.defined.get(x)
                if d is not None and self.arithmetic(d) and self.once(d):
                    self.settle(d, False)

    def settle_other_ends(self):
        """the expressions that end in a store, a call or a vector"""
        f = self.f
        for i, line in enumerate(f.lines):
            if i and (i not in f.steps or i in f.merged):
                m = STORE.match(line)
                for x in set(TOKEN.findall(line)):
                    d = f.defined.get(x)
                    if d is not None and d in f.steps and self.arithmetic(d) and self.once(d):
                        self.settle(d, bool(m) and m.group(2) in self.kept)

    def starts_in_sse(self, i):
        """whether the expression that ends in the variable of line i starts from a value that SSE has worked out. A number that
        was read from memory for several uses is none: the float unit reads it from there again."""
        f, lines = self.f, self.expression(i)[0]
        return any(d is not None and d not in lines and d not in self.shared and self.start(d, k, i) == "sse"
                   for k in lines for d in map(f.defined.get, f.operands(k)))

    def variables_of_the_unit(self):
        """more variables that only the float unit uses beside them and that are worked out there"""
        f, widens = self.f, lambda u: self.f.steps.get(u, ("",))[0] == "widen"
        # one that starts from none of SSE
        variables = self.shared | {i for i in f.steps if self.arithmetic(i) and not self.once(i) and i not in self.on}
        more = set()
        for i in variables - self.only:
            beside = [u for u in f.reads(i) if f.here(i, u)]
            if beside and all(u in self.on or widens(u) for u in beside) and (
                    i in self.shared or not self.starts_in_sse(i)):
                more.add(i)
        # one that the arms of a branch set, if the float unit made what one of them gives it
        for i, (kind, m) in f.steps.items():
            if i in self.only or not self.joined(i):
                continue
            reads = self.reads_behind(i)
            given = f.operands(i) if kind == "choice" else [x for x, _ in EDGE.findall(m.group(3))]
            if reads and any(f.defined.get(x) in self.on for x in given) and all(u in self.on or widens(u) for u in reads):
                more.add(i)
        return more


def on_the_stack(function, place):
    """Is an address that of a variable of the function itself, or of a part of one (not of one an assembly block names)"""
    while True:
        line = function.lines[function.defined.get(place, 0)]
        if " = alloca " in line:
            return not any(" asm " in function.lines[u] for u in function.uses.get(place, ()))
        m = PLACE.match(line)
        if not m or m.group(1) != place:
            return False
        place = m.group(2)


def in_memory(function, on, stored, before):
    """The variables of the float unit that the console's compiler keeps in memory, so that they are rounded, and the uses
    that find the unrounded value all the same: {(line, line of the use)}. The unit is a stack: a value can wait there while
    nothing but the unit asks for it, no function is called, and what was put there before it is not wanted first."""
    f, memory, direct = function, set(stored or ()) | function.rounded, set()
    whole = stored is None
    first = {}
    for i, b in enumerate(f.place):
        first.setdefault(b, i)

    def lasts(i, u):
        """is the value of line i still on the unit at line u"""
        if f.here(i, u):
            return reaches(f, i, u)
        name = f.steps[i][1].group(1)
        # (what a phi reads is read at the end of the way that hands it over)
        ends = [f.labels.get(plain(way), 0) for x, way in EDGE.findall(f.lines[u]) if x == name] \
            if f.steps.get(u, ("",))[0] == "phi" else [f.stretch[u]]
        if any(b != f.stretch[i] and b in f.loops(f.stretch[i]) for b in ends):
            return False
        if f.steps.get(u, ("",))[0] == "choice" and not whole:
            return u in on and f.stretch[i] in (f.stretch[u], *range(f.blocks, max(f.stretch) + 1)) and reaches(f, i, u)
        if f.steps.get(u, ("",))[0] == "phi":
            return (whole or u in on) and all(name in before[1][f.labels.get(plain(way), 0)]
                                              for x, way in EDGE.findall(f.lines[u]) if x == name)
        return f.stretch[u] < f.blocks and name in before[0][f.stretch[u]] and not any(f.stores[first[f.stretch[u]]:u]) and (
            whole or u in on or f.steps.get(u, ("",))[0] in ("widen", "return"))

    values = [i for i in sorted(on) if len(f.reads(i)) > 1 or f.reads(i) and not f.here(i, f.reads(i)[0])]
    memory |= {i for i in values if not all(lasts(i, u) for u in f.reads(i))}

    def end(i):
        """the last line of the expression that line i is a part of"""
        while i in f.steps and len(f.reads(i)) == 1 and f.here(i, f.reads(i)[0]):
            i = f.reads(i)[0]
        return i

    def opens_sum(i, u):
        """whether line u is the square of the value that was made last, line i, in a sum of squares: the console begins with
        it, wherever it stands in the source"""
        squared = u in on and f.operands(u) == [f.steps[i][1].group(1)] * 2
        return squared and not any(f.stores[i + 1:u]) and all(
            end(k) == end(u) and (len(set(f.operands(k))) == 1 or f.steps[k][1].group(2) == "fadd")
            for k in range(i + 1, u) if k in f.steps)

    # what has to last over a branch, or beside others
    last = {i: max([u for u in f.reads(i) if f.here(i, u)] or [i]) for i in values}
    over = {i for i in values if any(not f.here(i, u) for u in f.reads(i))}
    memory |= {i for i in over - memory if f.steps[i][0] != "phi" and len(f.dropped(i)) > 1}
    # a variable that an arm works on in place (t *= x) and that is wanted behind it lies at the bottom on every way
    carried = carried_on(f, on, memory) if whole else set()
    memory |= summed_in_field(f, on) if whole else set()
    for n, i in enumerate(values):
        if i in memory or f.steps[i][0] == "phi" or i in carried:
            continue
        beside = [k for k in values[:n] if k not in memory and k not in carried and f.stretch[k] == f.stretch[i] and
                  (k in over or last[k] > i)]
        away = {f.stretch[u] for k in [i] + [k for k in beside if k in over] for u in f.reads(k) if not f.here(k, u)}
        if i in over and any(f.outlives(i, k) for k in beside) and (len(away) > 1 or not over.issuperset(beside)):
            from_it = [k for k in beside if k in over and i in f.reads(k) and
                       f.defined.get(f.steps[i][1].group(4)) not in on - {k}]
            memory |= set(from_it) if from_it and len(from_it) == len(beside) else {i}
        elif i not in over:
            for k in beside:
                if k in over or last[k] >= last[i] or end(last[k]) == end(last[i]):
                    continue
                others = [q for q in beside if q != k and (q in over or last[q] > last[k])]
                with_top = f.steps[i][1].group(1) in f.operands(last[k]) if last[k] in f.steps else False
                if any(q > k for q in others) and not with_top or any(q < k for q in others):
                    memory.add(i)
                    break
    for i in on - f.rounded:
        reads = f.reads(i)
        if i not in memory:
            direct.update((i, u) for u in reads if lasts(i, u))
            continue
        # The store leaves the value on the unit for a step right behind it that begins with it, and for a second store.
        near = [u for u in reads if u > i and f.here(i, u)]
        if not near or any(f.stores[i + 1:near[0]]):
            continue
        copy = next((u for u in near if STORE.match(f.lines[u])), None)
        if copy is not None and not any(u in f.steps and u not in on for u in near if u < copy):
            direct.update((i, u) for u in near if u < copy)
        u = near[0]
        if begins(f, i, u, on, memory) and not any(k in on or MATHS.match(f.lines[k]) or IN_DOUBLE.match(f.lines[k]) or
                                           f.lines[k].startswith("  store ") for k in range(i + 1, u)):
            direct.add((i, u))
        direct.update((i, u) for u in near if opens_sum(i, u))
    return memory, direct


def carried_on(function, on, memory):
    """The values of the variables that an arm of a branch works on in place, and the results of that: one phi reads both."""
    f, out = function, set()
    for u, step in f.steps.items():
        if step[0] != "phi" or u not in on:
            continue
        own = {f.defined.get(x) for x, way in EDGE.findall(f.lines[u])} - {None}
        for i in own & on - memory:
            steps, todo = {i}, [i]           # the expression that ends at line i
            while todo:
                for x in f.operands(todo.pop()):
                    d = f.defined.get(x)
                    if d is not None and d not in steps and f.stretch[d] == f.stretch[i] and len(f.reads(d)) == 1 and d in f.steps:
                        steps.add(d)
                        todo.append(d)
            before = {k for k in own if k != i and steps & set(f.reads(k))}
            if before:
                out |= {i} | before & on - memory
    return out


def summed_in_field(function, on):
    """The values that a loop adds up in a field (field += number): the console reads the field anew in each turn. clang reads it
    once and carries the sum along, as it does with a variable that is stored in each turn; that one began with no field."""
    f, out, turning = function, set(), function.loops(-1)
    for u, step in f.steps.items():
        if step[0] != "phi" or f.stretch[u] not in turning:
            continue
        edges = EDGES.findall(f.lines[u])
        for x, way in edges:
            i = f.defined.get(x)
            if i not in on or i < u:
                continue
            fields = {m.group(2) for m in map(STORE.match, f.lines[i:]) if m and m.group(1) == x}
            for y, before in edges:
                begun = [re.match(r"  store float %s, ptr (%s)," % (re.escape(y), NAME), line) or
                         re.match(r"  %s = load float, ptr (%s)," % (re.escape(y), NAME), line) for line in f.lines[:u]]
                if y != x and fields & {m.group(1) for m in begun if m}:
                    out.add(i)
    return out


def begins(function, i, use, on, memory):
    """Does the console's code for line use begin with the value of line i"""
    f, name = function, function.steps[i][1].group(1)
    kind, m = f.steps.get(use, ("", None))
    if kind == "widen" or kind == "intrinsic" and use in on:
        return True
    if kind == "compare":
        # a > b puts b on the unit first; what clang writes as "not a <= b" is the same comparison
        if f.whole:
            return m.group(4) == name            # (the other one is compared where it lies)
        right = m.group(3) in ("ogt", "oge", "ult", "ule", "oeq", "une", "ueq", "one")
        return m.group(5 if right else 4) == name
    if kind != "binary" or use not in on:
        return False
    left = f.defined.get(m.group(4))
    if m.group(4) == name:
        return True
    if name.endswith('.inverse"') and left in on:
        return False                             # (the inverse is worked out ahead of what it is multiplied with)
    # behind another value of the unit it is the second operand, taken from memory if the first has to be read from there
    return left not in memory if left in on else m.group(2) in ("fadd", "fmul")


def reaches(function, i, use):
    """Within one stretch: is the value of line i still on the float unit at line use"""
    f = function
    if not any(f.stores[i + 1:use]):
        return True
    # the console's compiler works a value that is used once out where it is used, behind the call, unless the call could
    # change a number that it starts from, or it is made of what an earlier call returned
    return f.steps[i][0] != "call" and len(f.uses.get(f.steps[i][1].group(1), ())) == 1 and not f.from_memory(i) and \
        not f.from_call(i)


def lasting(function, on):
    """By stretch, the values that are on the float unit as it begins, on every way there, and as it ends."""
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
        if i in on and b < f.blocks:         # (an arm that part() made leads nowhere but to its choice)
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


TURNS = re.compile(r"^  %s = icmp (?:eq|ne|ult|slt|ule|sle) i\d+ %s, [1-8]$" % (NAME, NAME))
LOADED = re.compile(r"^  (%s) = load float, ptr (%s)?" % (NAME, NAME))
LOAD = re.compile(r"^  %s = load float, ptr ((?:%s|@(?:\"[^\"]*\"|[-\w$.]+)))," % (NAME, NAME))
PLACE = re.compile(r"^  (%s) = getelementptr [^,]*, ptr (%s)," % (NAME, NAME))
STORE = re.compile(r'^  store float (%s), ptr ((?:%s|@(?:"[^"]*"|[-\w$.]+))),' % (NAME, NAME))
WIDENED = re.compile(r"^  (%s) = fpext (?:%s)float (%s) to double" % (NAME, FLAG, NAME))
RESULT = re.compile(r"^  (%s) = " % NAME)
MATHS = re.compile(r'^  %s = (?:tail |notail )?call [^@]*\bdouble @"?(?:llvm\.|(?:\\01_?)?port_x87_)?(?:%s)(?:\.f64)?"?\(' % (
    NAME, "|".join(MATHEMATICAL)))
PLAIN = re.compile(r"^  %s = (?:fpext|fptrunc|fadd|fsub|fmul|fdiv|fneg|"
                   r"(?:tail )?call [^@]*(?:float|double) @llvm\.fabs\.) ?" % NAME)
IN_DOUBLE = re.compile(r"^  (%s) = (fadd|fsub|fmul|fdiv|fneg) (%s)double (%s)(?:, (%s))?(.*)$" % (NAME, FLAG, VALUE, VALUE))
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


def returns(lines):
    """The function with its returns where the source has them: clang leads them all to one, and each hands its value over to
    a phi there, by the name of retval (any other is a variable of the source). What a return works out is on the float unit."""
    for i in range(len(lines) - 1, 0, -1):
        m = CHOICE.match(lines[i])
        if m and plain(m.group(1)).startswith("retval") and i + 1 < len(lines) and lines[i + 1] == "  ret float " + m.group(1):
            # (two short returns, of which clang has made a choice)
            arms = ["%s.%s" % (plain(m.group(1)), x) for x in ("first", "second")]
            return lines[:i] + ['  br i1 %s, label %%"%s", label %%"%s"' % (m.group(3), *arms), "", '"%s":' % arms[0],
                                "  ret float " + m.group(4), "", '"%s":' % arms[1], "  ret float " + m.group(5)] + lines[i + 2:]
        m = PHI.match(lines[i])
        if not m or not plain(m.group(1)).startswith("retval") or not LABEL.match(lines[i - 1]) or i + 1 >= len(lines) or \
                lines[i + 1] != "  ret float " + m.group(1):
            continue
        label, edges = LABEL.match(lines[i - 1]).group(1).strip('"'), EDGE.findall(m.group(3))
        out, at, left = list(lines), None, []
        ends = {}                # by stretch: the line of its branch, if that leads nowhere but here
        for k, line in enumerate(lines):
            head = LABEL.match(line)
            at = head.group(1).strip('"') if head and k else at
            to = LEADS.match(line)
            if to and to.group(1).strip('"') == label:
                ends[at] = k
        for x, way in edges:
            if plain(way) in ends:
                out[ends[plain(way)]] = "  ret float " + x
            else:
                left.append("[ %s, %s ]" % (x, way))
        if len(left) == len(edges):
            return lines
        if left:
            out[i] = "  %s = phi %sfloat %s%s" % (m.group(1), m.group(2), ", ".join(left), m.group(4))
        else:
            del out[i - 1:i + 2]
        return out
    return lines


def arms(lines):
    """The function with each step back in the arm of a branch that it stood in. Of `if (c) x *= y;` clang makes one step for both
    arms, x * (c ? y : 1); here it becomes a choice again, between x and x * y."""
    uses = collections.Counter(name for line in lines[1:] for name in set(TOKEN.findall(line)))
    folded = {}                                          # {the choice's name: (its line, the step's word, the number)}
    for line in lines:
        choice = CHOICE.match(line)
        kind = choice and ONE_ARM.get(re.match(r"%([a-z]*)", choice.group(1)).group(1))
        if kind and kind[1] in choice.groups()[3:5] and uses[choice.group(1)] == 2:      # (its own line and the step)
            folded[choice.group(1)] = (choice,) + kind
    out, gone = [], set()
    for line in lines:
        step = STEP_OF_TWO.match(line)
        name = folded_operand(step, folded) if step else None
        if name is None:
            out.append(line)
            continue
        choice, word, nothing = folded[name]
        result, _, flags, left, right = step.groups()
        x = right if name == left else left
        _, _, condition, first, second = choice.groups()[:5]
        y = second if first == nothing else first
        out.append("  %s = %s %sfloat %s, %s" % (name, word, flags, y if name == left else left, y if name == right else right))
        out.append("  %s = select i1 %s, float %s, float %s" % (
            (result, condition) + ((x, name) if first == nothing else (name, x))))
        gone.add(choice.group(0))
    return [line for line in out if line not in gone]


def folded_operand(step, folded):
    """the operand of a step that is one of these choices; what is taken away, or divided by, stands second"""
    _, word, _, left, right = step.groups()
    for name in (right,) if word in ("fsub", "fdiv") else (left, right):
        if name in folded and folded[name][1] == word:
            return name
    return None


def branches(lines):
    """The function with a new stretch where the source has a branch that clang has folded: behind each choice (select) between
    two floats, and behind each comparison of floats that no branch follows (one part of a condition, or a truth that is
    kept). The console's processor makes no choice and no truth of floats without a branch."""
    uses = {}
    for i, line in enumerate(lines[1:], 1):
        for name in set(TOKEN.findall(line)):
            uses.setdefault(name, []).append(i)
    out, label, moved = [], None, {}
    for i, line in enumerate(lines):
        m = LABEL.match(line)
        if m and i:
            label = m.group(1).strip('"')
        out.append(line)
        m = CHOICE.match(line)
        after = CHOICE.match(lines[i + 1]) if m and i + 1 < len(lines) else None
        split = m and not (after and after.group(3) == m.group(3))
        if " = fcmp " in line:
            others = [u for u in uses[RESULT.match(line).group(1)] if u != i]
            split = len(others) > 1 or others and not lines[others[0]].startswith("  br i1 ")
        if split and label:
            new = '%s.behind%d' % (moved.get(label, label).split(".behind")[0], i)
            out += ['  br label %%"%s"' % new, "", '"%s":' % new]
            moved[label] = new
    if not moved:
        return lines
    way = lambda m: '[ %s, %%"%s" ]' % (m.group(1), moved[plain(m.group(2))]) if plain(m.group(2)) in moved else m.group(0)
    return [EDGES.sub(way, line) if " = phi " in line else line for line in out]


def without_notes(line):
    """What a line works out, as text: without its name and without what stands behind it for the optimiser."""
    return re.sub(r"(?:, ![-\w.]+(?: !\d+)?| #\d+)+$", "", line.split(" = ", 1)[1])


def in_floats(lines):
    """The function with the arithmetic that serves a root in floats again: compat/math.h asks clang for doubles there, and
    so hides that the same sum or quotient stands elsewhere in the function too. How exact it is, held() decides."""
    source, new, uses = {}, {}, {}
    for i, line in enumerate(lines[1:], 1):
        for name in set(TOKEN.findall(line)):
            uses.setdefault(name, []).append(i)

    def short(value):
        """the float whose double form a value is, or None"""
        if value.startswith("%"):
            return source.get(value)
        n = number(value, "double")
        try:
            return value if n is not None and struct.unpack("f", struct.pack("f", n))[0] == n else None
        except OverflowError:
            return None

    for i, line in enumerate(lines):
        m = WIDENED.match(line)
        if m:
            source[m.group(1)] = m.group(2)
            continue
        m = IN_DOUBLE.match(line)
        if not m or "contract" not in m.group(3):
            continue
        parts = [short(x) for x in (m.group(4), m.group(5)) if x]
        if None in parts or not any(x.startswith("%") for x in parts):
            continue
        name = '%%"%s.float"' % plain(m.group(1))
        source[m.group(1)] = name
        new[i] = ["  %s = %s %sfloat %s%s" % (name, m.group(2), m.group(3), ", ".join(parts), m.group(6)),
                  "  %s = fpext float %s to double" % (m.group(1), name)]
    # only what ends in a root and its like is worked out so; a double of the source stays one
    made, good = {RESULT.match(lines[i]).group(1): i for i in new}, set(new)
    while True:
        bad = {i for name, i in made.items() if i in good and not (
            all(u == i or MATHS.match(lines[u]) or u in good for u in uses[name]) and
            all(made.get(x, i) in good for x in TOKEN.findall(lines[i])))}
        if not bad:
            break
        good -= bad
    out = []
    for i, line in enumerate(lines):
        out += new[i] if i in good else [line]
    return out


def equal_results(lines, repeated, asked):
    """The function with one call for each result of a root, a sine and their like: a second call with the same number, on a
    way that has the first behind it, takes the first one's result, and what is worked out from both in the same way is one
    value too. clang leaves both calls standing, since each may report an error of its own. repeated gets the results' names,
    asked those of the numbers that several calls asked for: they are variables, not a part of one root's expression."""
    calls = {}
    for i, line in enumerate(lines):
        if MATHS.match(line):
            calls.setdefault(without_notes(line), []).append(i)
    if not calls:
        return lines
    f = Function(lines)
    over = dominators(f.blocks, f.ways())
    seen, instead, gone, squares = {}, {}, set(), set()
    for i in sorted(f.steps):
        kind, m = f.steps[i]
        if kind == "binary" and (m.group(2) == "fmul" and m.group(4) == m.group(5) or m.group(2) == "fadd" and all(
                f.defined.get(x) in squares for x in (m.group(4), m.group(5)))):
            squares.add(i)
    for i, line in enumerate(lines):
        m = RESULT.match(line)
        if not m or not (MATHS.match(line) or PLAIN.match(line)):
            continue
        what = TOKEN.sub(lambda t: instead.get(t.group(0), t.group(0)), without_notes(line))
        # (behind a branch a square, and a sum of squares, is worked out again)
        far = i not in squares
        first = next((k for k in seen.get(what, ())
                      if f.stretch[k] == f.stretch[i] or far and f.stretch[k] in over[f.stretch[i]]), None)
        if first is None:
            seen.setdefault(what, []).append(i)
        else:
            instead[m.group(1)] = RESULT.match(lines[first]).group(1)
            gone.add(i)
            if MATHS.match(line):
                asked |= {m.group(3) for k in map(f.defined.get, TOKEN.findall(line.split(" = ")[1])) if k is not None
                          for kind, m in [f.steps.get(k, ("", None))] if kind == "widen"}
            if NARROW.match(line) and all(len(f.reads(k)) == 1 or instead[m.group(1)] in repeated for k in (first, i)):
                repeated.add(instead[m.group(1)])
    return [TOKEN.sub(lambda t: instead.get(t.group(0), t.group(0)), line) for i, line in enumerate(lines) if i not in gone]


def widened_at_use(lines):
    """The function with the double form of a float worked out where it is wanted: clang makes it once for all uses, and the
    question where the number itself is read has to be asked for each."""
    forms, uses = {}, {}
    for i, line in enumerate(lines):
        m = WIDENED.match(line)
        if m:
            forms[m.group(1)] = (i, m.group(2))
    if not forms:
        return lines
    for i, line in enumerate(lines):
        for name in set(TOKEN.findall(line)) & set(forms):
            if i != forms[name][0]:
                uses.setdefault(name, []).append(i)
    apart = {name for name, those in uses.items() if not any(" = phi " in lines[u] for u in those)}
    drop, out = {i for name, (i, _) in forms.items() if name in apart or name not in uses}, []
    for i, line in enumerate(lines):
        if i in drop:
            continue
        for name in sorted(set(TOKEN.findall(line)) & apart):
            here = '%%"%s.at%d"' % (plain(name), i)
            out.append("  %s = fpext float %s to double" % (here, forms[name][1]))
            line = TOKEN.sub(lambda t: here if t.group(0) == name else t.group(0), line)
        out.append(line)
    return out


def divisions(lines, repeated, divisors):
    """The function's divisions as the console's compiler does them. divisors gets the names of those with one inverse."""
    widened = {m.group(1): m.group(2) for m in map(WIDENED.match, lines) if m}
    found = by_variables(lines)
    # what a root is taken of is a double here; where its divisor divides floats too, all have the one inverse, a float
    for divisor, kind in list(found):
        if kind == "double" and (widened.get(divisor), "float") in found:
            found[widened[divisor], "float"] += found.pop((divisor, kind))
    if not any(len(those) > 1 for those in found.values()):
        return lines
    f = Function(lines)
    # a whole number divided by a whole number stands by itself
    whole_number = lambda name: f.steps.get(f.defined.get(widened.get(name, name)), ("",))[0] == "from"
    quotients = Quotients(f)
    for (divisor, kind), those in found.items():
        those = sorted(((i, m) for i, m in those if not (whole_number(divisor) and whole_number(m.group(4)))), key=lambda d: d[0])
        if len(those) > 1 and not written_out(f, divisor, those[0]):
            if divisor not in repeated:
                divisors.add(divisor)
            quotients.share(divisor, kind, those)
    return quotients.text()


def by_variables(lines):
    """The divisions by a variable: {(its name, the type): [(line, match)]}. In place of one by a constant its line gets the
    product with the inverse."""
    found = {}
    for i, line in enumerate(lines):
        m = DIVISION.match(line) if " = fdiv " in line else None
        if not m or "contract" not in m.group(2):
            continue
        if m.group(5).startswith("%"):
            found.setdefault((m.group(5), m.group(3)), []).append((i, m))
            continue
        divisor = number(m.group(5), m.group(3))
        if divisor is not None:
            try:
                inverse = written(1.0 / divisor, m.group(3))
            except (ZeroDivisionError, OverflowError):
                continue
            lines[i] = "  %s = fmul %s%s %s, %s%s" % (m.group(1), m.group(2), m.group(3), m.group(4), inverse, m.group(6))
    return found


def written_out(function, divisor, first):
    """What stands written out as the divisor of each quotient is worked out behind the FIRST one's own number, a variable before
    it: by such a product or sum the console divides each time."""
    f, (line, m) = function, first
    by, own = f.defined.get(divisor), f.defined.get(m.group(4))
    return f.steps.get(by, ("",))[0] == "binary" and f.steps.get(own, ("",))[0] == "binary" and own < by < line and \
        f.stretch[own] == f.stretch[by] == f.stretch[line] and len(f.reads(own)) == 1


class Quotients:
    """Divisions by one number: one of 1, the inverse, and a product for each"""

    def __init__(self, function):
        self.f, self.over = function, dominators(function.blocks, function.ways())
        self.new = {}            # by line: what stands in its place
        self.gone = set()        # the lines whose work a product has taken over
        self.places = re.findall(r"float [^,()]*?(%s)(?=[,)])" % NAME, function.lines[0])

    def text(self):
        out = []
        for i, line in enumerate(self.f.lines):
            out += self.new.get(i, [line]) if i not in self.gone else []
        return out

    def share(self, divisor, kind, those):
        """The divisions of one divisor. An inverse serves every one that it stands before on each way there."""
        over, stretch = self.over, self.f.stretch
        heads = []               # (line, stretch, name) of the divisions of 1 that others can use
        for i, m in those:
            alone = number(m.group(4), kind) == 1.0
            head = next((h for h in heads if h[0] < i and h[1] in over[stretch[i]]), None)
            if head is None:
                if not any(k > i and stretch[i] in over[stretch[k]] for k, _ in those):
                    continue
                if alone and m.group(3) == kind:
                    heads.append((i, stretch[i], m.group(1)))
                    continue
                head = i, stretch[i], '%%"%s.inverse"' % plain(m.group(1))
                heads.append(head)
                self.new[i] = ["  %s = fdiv %s%s %s, %s" % (head[2], m.group(2), kind, written(1.0, kind), divisor)]
            inverse, own = head[2], self.new.setdefault(i, [])
            if m.group(3) != kind:
                inverse = m.group(1) if alone else '%%"%s.by"' % plain(m.group(1))
                own.append("  %s = fpext float %s to double" % (inverse, head[2]))
                if alone:
                    continue
            own += self.product(i, m, inverse)

    def product(self, i, m, inverse):
        """The lines of what line i divides, times the inverse. Where that is a product itself, what is worked out or read comes
        first, then the inverse, parameters and constants."""
        parts, steps = self.factors(m.group(4), i)
        if len(parts) == 1:
            return ["  %s = fmul %s%s %s, %s%s" % (m.group(1), m.group(2), m.group(3), m.group(4), inverse, m.group(6))]
        self.gone |= set(steps)
        arguments = self.f.arguments
        early = [x for x in parts if x.startswith("%") and x not in arguments]
        order = early + [inverse] + sorted((x for x in parts if x in arguments), key=self.places.index) + [
            x for x in parts if not x.startswith("%")]
        out, have = [], order[0]
        for n, x in enumerate(order[1:-1]):
            step = '%%"%s.%d"' % (plain(m.group(1)), n)
            out.append("  %s = fmul %s%s %s, %s" % (step, m.group(2), m.group(3), have, x))
            have = step
        return out + ["  %s = fmul %s%s %s, %s%s" % (m.group(1), m.group(2), m.group(3), have, order[-1], m.group(6))]

    def factors(self, name, user):
        """(the factors of a product that serves line user alone, the lines that work it out)"""
        f, i = self.f, self.f.defined.get(name)
        kind, m = f.steps.get(i, ("", None))
        if kind != "binary" or m.group(2) != "fmul" or "contract" not in m.group(3) or f.uses[name] != [user] or \
                f.stretch[i] != f.stretch[user] or i in self.new:
            return [name], []
        left, right = self.factors(m.group(4), i), self.factors(m.group(5), i)
        return left[0] + right[0], left[1] + right[1] + [i]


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
    """One function with the values that lie on the float unit in double, and how many of them there are; needed gets the names
    of the intrinsics it calls for that."""
    if not any("float" in line or "fdiv" in line for line in lines):
        return lines, 0
    repeated, divisors, asked = set(), set(), set()
    lines = equal_results(in_floats(branches(arms(returns(named(lines))))), repeated, asked)
    lines = divisions(widened_at_use(lines), repeated, divisors)
    f = Function(lines, in_place, divisors, whole)
    f.asked = asked
    if not whole:
        f.part()
    f.sink()
    on, stored = held(f, whole)
    if not on and not FLOAT_RESULT.match(lines[0]):
        return lines, 0
    return Unrounded(f, on, stored, whole, needed).text(), len(on)


class Unrounded:
    """The new text of one function: every result on the float unit has an unrounded form, a double, beside the rounded one"""

    def __init__(self, function, on, stored, whole, needed):
        self.f, self.on, self.needed = function, on, needed
        before, self.after = lasting(function, on)
        self.memory, self.direct = in_memory(function, on, stored, (before, self.after))
        self.back = read_back(function, on) if whole else {}
        self.exact = set()       # values of which the double form of the rounded float is asked for

    def unrounded(self, name):
        return '%"' + plain(name) + '.unrounded"'

    def widened(self, name):
        self.exact.add(name)
        return '%"' + plain(name) + '.exact"'

    def is_there(self, name, at):
        """whether the unrounded value of name can be read at line at"""
        i = self.f.defined.get(name)
        if i is None or i not in self.on or name in self.back and at > self.back[name][0] and at != self.back[name][1]:
            return False
        return (i, at) in self.direct

    def leaves(self, name, b):
        """whether the unrounded value of name can be read at the end of stretch b"""
        i = self.f.defined.get(name)
        return i in self.on and i not in self.memory and name in self.after[b] and name not in self.back

    def wide(self, name, at):
        if not name.startswith("%"):
            return name
        return self.unrounded(name) if self.is_there(name, at) else self.widened(name)

    def text(self):
        out = [self.line(i) for i in range(len(self.f.lines))]
        behind = self.exact_forms()
        text, late = [], []      # late: what a stretch's phis need, behind the last of them
        for i, new in enumerate(out):
            if " = phi " in self.f.lines[i]:
                text.append(new[0])
                late += new[1:] + behind.get(i, [])
            else:
                text += late + new + behind.get(i, [])
                late = []
        return text

    def exact_forms(self):
        """by line: the double forms of rounded values that stand behind it"""
        behind, lines = {}, self.f.lines
        for name in sorted(self.exact):
            i = self.f.defined.get(name)
            if i is None:        # an argument: at the head of the first stretch
                i = 1 if len(lines) > 1 and LABEL.match(lines[1]) else 0
            behind.setdefault(i, []).append('  %%"%s.exact" = fpext float %s to double' % (plain(name), name))
        return behind

    def line(self, i):
        """what stands in the place of line i"""
        line = self.f.lines[i]
        kind, m = self.f.steps.get(i, (None, None))
        if i == 0:
            return [FLOAT_RESULT.sub(r"\1double \2", line)]
        if kind == "return":
            stored = self.f.rounds_result and m.group(1).startswith("%")
            return ["  ret double %s%s" % (self.widened(m.group(1)) if stored else self.wide(m.group(1), i), m.group(2))]
        if i in self.on:
            name = m.group(1)
            value = "  %s = %s" % (self.unrounded(name), self.value(i, kind, m))
            # nothing may stand between a call of this kind and the return
            last = kind == "call" and m.group(2).startswith("musttail")
            return [value] if last else [value, "  %s = fptrunc double %s to float" % (name, self.unrounded(name))]
        if kind == "compare" and any(self.is_there(x, i) for x in self.f.operands(i) if x.startswith("%")):
            return ["  %s = fcmp %s%s double %s, %s%s" % (m.group(1), m.group(2), m.group(3), self.wide(m.group(4), i),
                                                          self.wide(m.group(5), i), m.group(6))]
        if kind in ("widen", "to") and m.group(3).startswith("%") and self.is_there(m.group(3), i):
            if kind == "widen":
                return ["  %s = bitcast double %s to double" % (m.group(1), self.unrounded(m.group(3)))]
            return ["  %s = %s double %s to %s%s" % (m.group(1), m.group(2), self.unrounded(m.group(3)), m.group(4), m.group(5))]
        return [line]

    def value(self, i, kind, m):
        """the step of line i in double"""
        if kind == "narrow":
            return "bitcast double %s to double" % m.group(3)
        if kind == "call":
            return "%s %sdouble %s" % (m.group(2), m.group(3), m.group(4))
        if kind == "from":
            return "%s %s%s %s to double%s" % (m.group(2), m.group(3), m.group(4), m.group(5), m.group(6))
        if kind == "negate":
            return "fneg %sdouble %s%s" % (m.group(3), self.wide(m.group(4), i), m.group(5))
        if kind == "binary":
            # (a stored value times itself: the one still on the unit, the other read from memory)
            left, right = m.group(4), m.group(5)
            square = right == left and self.f.defined.get(right) in self.memory
            return "%s %sdouble %s, %s%s" % (m.group(2), m.group(3), self.wide(left, i),
                                             self.widened(right) if square else self.wide(right, i), m.group(6))
        if kind == "intrinsic":
            self.needed.add(m.group(4))
            return "%s %sdouble @llvm.%s.f64(%s)%s" % (m.group(2), m.group(3), m.group(4), ", ".join(
                "double " + self.wide(x, i) for x in self.f.operands(i)), m.group(6))
        if kind == "choice":
            return "select %si1 %s, double %s, double %s%s" % (
                m.group(2), m.group(3), self.wide(m.group(4), i), self.wide(m.group(5), i), m.group(6))
        ways = []                # a phi
        for x, label in EDGE.findall(m.group(3)):
            if x.startswith("%"):
                x = self.unrounded(x) if self.leaves(x, self.f.labels.get(plain(label), 0)) else self.widened(x)
            ways.append("[ %s, %s ]" % (x, label))
        return "phi %sdouble %s%s" % (m.group(2), ", ".join(ways), m.group(4))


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
    text, absolute = re.subn(r"\bdouble @fabs\((?=double .*\) *(?:#\d+)?$)", "double @llvm.fabs.f64(", "\n".join(out), flags=re.M)
    if absolute:
        needed.add("fabs")
    for name in sorted(needed):
        if not re.search(r"^declare double @llvm\.%s\.f64\(" % name, text, re.M):
            text += "\ndeclare double @llvm.%s.f64(%s)\n" % (name, ", ".join(["double"] * (3 if name == "fmuladd" else 1)))
    return text, count


def as_calls(text):
    """The functions of float_returns.txt stay calls until the roundings are settled, also those that the source marks inline:
    the console's linker left them calls."""
    def marked(m):
        head = m.group(0)
        return re.sub(r"( #\d+)(?= )", r"\1 noinline " + A_CALL, head, count=1) if gives_rounded(head) else head

    return re.sub(r"^define [^\n]*\{$", marked, text, flags=re.M)


def free_to_inline(text):
    """What the first run was told to leave a call, the second may take in. A function that is marked inline and not to be
    taken in is so in the source, and stays so: other files call the copy that lies here."""
    freed = set(re.findall(r"^attributes #(\d+) =.*" + A_CALL, text, re.M))
    kept = set(re.findall(r"^define linkonce_odr [^\n]*? #(\d+) ", text, re.M)) - freed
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
# (clang makes the same of an absolute value and of a sign that the source clears in memory: the first stays a call)
AS_CALLS = "-fno-builtin-fabs"
A_CALL = '"port-a-call"'         # what as_calls() marks a function with


def rewritten(path, change):
    with open(path, errors="surrogateescape") as file:
        text = change(file.read())
    with open(path, "w", errors="surrogateescape") as file:
        file.write(text)


def code_writer(command):
    """The command without what only the reading of C++ needs, for a run that starts from the intermediate form."""
    words, skip = [command[0]], False
    for word, after in zip(command[1:], command[2:] + [""]):
        if skip:
            skip = False
        elif word in ("-include", "-o", "-I", "-D", "-isystem", "-idirafter", "-x") or \
                word == "-Xclang" and after.startswith(("-fno-wchar", "-fdefault-calling-conv")):
            skip = True
        elif not word.startswith(("-I", "-D", "-std=", "-include")) and not (
                word.endswith((".cpp", ".c", ".cc", ".ii")) and not word.startswith("-") and os.path.exists(word)):
            words.append(word)
    return words


def compile_rounded(command, whole, rule=None):
    """Compiles as command says, by way of the intermediate form. Returns clang's exit status. RULE: a file for clang's list
    of what it read.

    The first run stops short of three things, which the last does when the roundings are settled. The optimiser's own
    vectors would hide which steps are whose. A function it takes into its caller by itself would hand its result over
    unrounded where the console's compiler made a call and a store: only what the source marks inline or defines in a
    class is taken in. And a loop written out would show the same division several times.
    Where the file may use SSE, sums are put in the console's order between clang's reading and its optimiser."""
    target = command[command.index("-o") + 1]
    handle, middle = tempfile.mkstemp(suffix=".ll", prefix=".float-unit-", dir=os.path.dirname(target) or ".")
    os.close(handle)
    to_text = ["-S", "-emit-llvm", "-fno-discard-value-names"]
    optimise = ["-fno-vectorize", "-fno-slp-vectorize", "-fno-unroll-loops"] + [
        w for option in FIRST_RUN for w in ("-mllvm", option)]
    first, last = [w for w in command if w != "-c"], code_writer(command)
    first[first.index("-o") + 1] = middle
    first += to_text + ["-finline-hint-functions", AS_CALLS] + optimise
    if rule:
        first += ["-MD", "-MF", rule]
    try:
        done = subprocess.run(first + ([] if whole else ["-Xclang", "-disable-llvm-passes"]))
        if done.returncode == 0 and not whole:
            rewritten(middle, lambda text: as_calls(float_order.before(text)))
            done = subprocess.run([w for w in last if w != "-c"] + to_text + optimise + ["-x", "ir", middle, "-o", middle])
            if done.returncode == 0:
                rewritten(middle, float_order.after)
        if done.returncode == 0:
            rewritten(middle, lambda text: float_order.without_marks(free_to_inline(convert(text, whole)[0])))
            done = subprocess.run(last + ["-x", "ir", middle, "-o", target])
        return done.returncode
    finally:
        if os.path.exists(middle):      # clang takes it away itself when the file does not compile
            os.unlink(middle)


def list_one(words):
    """--list: prints what the program makes of a file of the intermediate form."""
    path = [w for w in words if w != "--whole"][0]
    with open(path, errors="surrogateescape") as file:
        text, count = convert(file.read(), "--whole" in words)
    sys.stdout.write(text)
    print("%s: %d results" % (path, count), file=sys.stderr)
    return 0
