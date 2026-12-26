"""port/compat/float_rules/function.py: one function of the intermediate form,
and the questions that every rule asks of it."""

import re

from float_rules.forms import (
    BINARY, CALL, CALLEE, CHOICE, COMPARE, EDGE, EDGES, FROM_INTEGER, INTRINSIC, IN_PLACE, LABEL, LOW_BYTE, MATHS,
    MERGED, NAME, NARROW, NEGATE, PHI, RESULT, RETURN, TOKEN, TO_INTEGER, TURNS, WIDEN, gives_rounded, is_call,
    is_vector_root, plain)


class Function:
    """One function of the intermediate form: its lines, the stretch each lies in, and what defines and uses each value."""

    def __init__(self, lines, in_place=IN_PLACE, divisors=(), whole=True):
        self.lines = lines
        self.divisors = divisors     # variables of the source of which one inverse serves several divisions
        self.asked = ()              # and those of which a root or a sine was taken twice
        self.stretch = []        # by line: the number of its basic block
        self.labels = {}
        self.stores = []         # by line: does it make the console store what lies on the float unit (a call)
        self.stores_far = []     # and what has to last over a branch as well
        number = 0
        head = lines[0]
        for i, line in enumerate(lines):
            m = LABEL.match(line)
            if m and i:
                number += i > 1      # the first label belongs to the head
                self.labels[m.group(1).strip('"')] = number
            self.stretch.append(number)
            called = is_call(line)
            if called:
                callee = CALLEE.search(line)
                called = not (callee and callee.group(1).strip('"') in in_place)
            self.stores.append(called)
            self.stores_far.append(called or is_vector_root(line))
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
        """Is the value of line i made of what a call has returned in the same stretch, through steps used only once"""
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
