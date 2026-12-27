"""port/compat/float_rules/on_the_unit.py: part of a compiler pass over LLVM's text form (__init__.py): which results of
a function are worked out on the float unit."""

import float_order
from float_rules.forms import EDGE, LOADED, PLACE, STORE, TOKEN, VARIABLE, plain
from float_rules.waiting import reaches


def held(function, whole):
    """Returns two sets of line numbers. The first contains results computed on the float unit and calls that
    return a rounded float in SSE. Both need a double form. The second contains results that an SSE expression
    in the same block reads from memory. It is None for a file without SSE. in_memory also treats the rounded
    calls as stored as soon as they return."""
    f, sources, on = function, set(), set()
    for i, (kind, m) in f.steps.items():
        if kind == "narrow":
            # a double from another basic block was stored there: where the source narrows it, it means the rounded number
            d = f.defined.get(m.group(3))
            if d is None or f.block[d] == f.block[i]:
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
    one purpose: its inner results are used nowhere else. What is used elsewhere too, or in another basic block, is a variable,
    and so is a number that is read from memory once for several uses."""

    def __init__(self, function, sources):
        self.f, self.sources = function, sources
        self.shared, self.kept = self.variables_in_memory()
        self.stored = set()      # what an expression in SSE reads: it lies in memory
        self.only = set()        # the variables that nothing but the float unit uses beside them

    def once(self, i):
        """an inner result of an expression"""
        reads, f = self.f.reads(i), self.f
        return len(reads) == 1 and f.used_in_block(i, reads[0]) and f.steps[i][1].group(1) not in f.divisors and \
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
        """the uses of such a variable in the basic block that begins there"""
        f = self.f
        return [u for u in f.reads(i) if f.block[u] == f.block[i] + (f.steps[i][0] == "choice")]

    def variables_in_memory(self):
        """the loads that are variables of SSE, and the places on the stack that are"""
        f, shared = self.f, set()
        for i, line in enumerate(f.lines):
            m = LOADED.match(line)
            if m and len(f.uses.get(m.group(1), ())) > 1:
                place = f.lines[f.defined.get(m.group(2), 0)]
                reads = [u for u in f.uses[m.group(1)] if f.block[u] == f.block[i]]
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
                    if d is not None and d not in lines and self.arithmetic(d) and f.block[d] == f.block[root] and \
                            all(u in lines for u in f.uses[x]) and not self.put_away(d, i):
                        lines.add(d)
                        more = True
        return lines, {self.start(d, i, root) for i in lines for d in map(f.defined.get, f.operands(i))
                       if d is not None and d not in lines}

    def start(self, d, i, root):
        """what kind of value line d gives to line i of the expression that ends at root, or None where that decides nothing"""
        f, here = self.f, self.f.block[d] == self.f.block[root]
        if d in self.unit and here:
            return "fresh" if d in self.sources and self.once(d) and reaches(f, d, i) else "float unit"
        if not here and self.reads_stored_field(i):
            return None
        if (self.arithmetic(d) or self.joined(d)) and d not in self.on:
            return "sse"
        # (what the float unit made or what lay in memory another basic block reads from there, as it does a parameter, but
        # for a loop)
        if (self.arithmetic(d) or d in self.sources or d in self.shared or d in f.rounded) and (
                here or f.block[root] in f.loops(f.block[d], False)):
            return "sse"
        return None

    def reads_stored_field(self, i):
        """whether line i works with a value of the float unit and a field that the function has stored: behind a branch the float
        unit reads that from memory"""
        f = self.f
        kind, m = f.steps.get(i, ("", None))
        return kind == "binary" and float_order.READS_FIELD in m.group(3) and any(
            f.defined.get(x) in self.unit for x in f.operands(i))

    def settle(self, i, ends_in_variable):
        """An expression that ends at line i: on the float unit or in SSE."""
        f = self.f
        lines, starts = self.expression(i)
        if i in self.only or "fresh" in starts or not ends_in_variable and "float unit" in starts and "sse" not in starts:
            self.on.update(lines)
            self.unit.update(lines - self.stored)
        else:
            self.to_sse.update(d for k in lines for d in map(f.defined.get, f.operands(k))
                               if d in self.unit and d not in lines and f.block[d] == f.block[i])

    def takes_from_the_unit(self, i):
        """Is line i an unrounded return, a widening to double, a root or its like, or a number cut on the float unit"""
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
                self.settle(i, ends_in_variable=True)
            elif self.takes_from_the_unit(i):
                # what stands there is worked out on the float unit in any case, but for a variable of SSE
                operand = f.operands(i)[0]
                d = f.defined.get(operand)
                if kind == "widen" and operand in f.asked and d in f.steps and self.arithmetic(d) and "sse" in self.expression(d)[1]:
                    self.settle(d, ends_in_variable=False)
                    continue
                lines = self.expression(i)[0] - {i}
                self.on |= lines
                self.unit |= lines - self.stored
                continue
            for x in f.operands(i) if not self.arithmetic(i) else ():
                d = f.defined.get(x)
                if d is not None and self.arithmetic(d) and self.once(d):
                    self.settle(d, ends_in_variable=False)

    def settle_other_ends(self):
        """the expressions that end in a store, a call or a vector"""
        f = self.f
        for i, line in enumerate(f.lines):
            if i and (i not in f.steps or i in f.merged):
                m = STORE.match(line)
                for x in set(TOKEN.findall(line)):
                    d = f.defined.get(x)
                    if d is not None and d in f.steps and self.arithmetic(d) and self.once(d):
                        self.settle(d, ends_in_variable=bool(m) and m.group(2) in self.kept)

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
            beside = [u for u in f.reads(i) if f.used_in_block(i, u)]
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
