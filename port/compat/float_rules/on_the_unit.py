"""Identify the results that the console computes on the float unit in one LLVM function.
This is part of the compiler pass described in __init__.py.

Start with held(function). It finds operations that use the float unit directly.
For files that also use SSE, follow Beside.held. It assigns whole expressions to the two units
and repeats the analysis as it finds more values that must be stored or used only on the float unit."""

import float_order
from float_rules.forms import (
    BEGINS_WITH_VARIABLE, EDGE, FIELD, IN_DOUBLES, LOADED, OF_A_COPY, RESULT, STORE, TOKEN, VARIABLE, plain)
from float_rules.waiting import reaches


def held(function):
    """Returns two sets of line numbers. The first contains results computed on the float unit and calls that
    return a rounded float in SSE. Both need a double form. The second contains results that an SSE expression
    in the same block reads from memory. It is None for a file without SSE. in_memory also treats the rounded
    calls as stored as soon as they return. function.whole is true for a file that the console builds without SSE."""
    f, whole = function, function.whole
    sources, on = set(), set()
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
        elif kind == "intrinsic" and m.group(4) != "fmuladd" and f.of_the_source(i) or f.narrowed(i):
            sources.add(i)
        elif whole and (kind in ("phi", "choice") or f.of_the_source(i)):
            # A storemerge is what both arms of a branch store to one field. Behind the branch the source reads that field
            # from memory. So such a result counts only if it is in merged: a phi that nothing but stores read.
            if kind not in ("phi", "choice") or "storemerge" not in plain(m.group(1)) or i in f.merged:
                on.add(i)
    on, stored = (on | sources, None) if whole else Beside(f, sources).held()
    return on | f.rounded, stored        # (a rounded result comes as a double too, and in_memory() has it stored at once)


class Beside:
    """Decide which results of a function the float unit computes and which SSE computes, in a file that uses both.
    The console's compiler chooses by whole expressions. An expression is what is worked out for
    one purpose: its inner results are used nowhere else. What is used elsewhere too, or in another basic block, is a variable,
    and so is a number that is read from memory once for several uses."""

    def __init__(self, function, sources):
        # sources: the lines that use the float unit whatever reads their results (see the function held)
        self.f, self.sources = function, sources
        self.shared = self.variables_in_memory()
        self.stored = set()      # what an expression in SSE reads: it lies in memory
        self.only = set()        # the variables that only the float unit reads in the basic block that gives them

    def once(self, i):
        """Return true if line i is an intermediate result used once in the same block.
        A shared divisor, a result stored across a call or a value passed through a record field
        counts as a separate variable even when it has just one use."""
        reads, f = self.f.reads(i), self.f
        return len(reads) == 1 and f.used_in_block(i, reads[0]) and f.steps[i][1].group(1) not in f.divisors and \
            not self.put_away(i, reads[0]) and not self.through_a_field(i, reads[0])

    def through_a_field(self, i, use):
        """whether the source stores the value of line i in a field and line use reads it there, where clang has taken the record
        apart: it is a variable, though it is read once"""
        return i not in self.sources and FIELD in self.f.steps[i][1].group(1) and use not in self.f.merged and \
            not STORE.match(self.f.lines[use])

    def put_away(self, i, use):
        """whether the value of line i is stored ahead of its use: it is made of what a call returned, and another call follows"""
        return any(self.f.stores[i + 1:use]) and self.f.from_call(i)

    def arithmetic(self, i):
        """Return true if either unit could compute line i: arithmetic of the game's own lines, or a conversion from an
        integer. The lines in sources do not count, since they use the float unit in any case."""
        return (self.f.of_the_source(i) or self.f.steps.get(i, ("",))[0] == "from") and i not in self.sources

    def joined(self, i):
        """Return true if line i selects the value of a source variable where branches meet.
        Skip stores that clang combines. A variable's name ends in a number after a period, or
        starts with cond for a choice in the source. Other names can stand for record fields
        that clang keeps out of memory or for choices that the pass restores."""
        kind, m = self.f.steps.get(i, ("", None))
        return kind in ("phi", "choice") and i not in self.f.merged and VARIABLE.search(plain(m.group(1)))

    def reads_behind(self, i):
        """Return the uses of line i, a variable that the arms of a branch set (joined), in the block behind the branch.
        A phi stands at the head of that block. A choice stands at the end of the block before it."""
        f = self.f
        return [u for u in f.reads(i) if f.block[u] == f.block[i] + (f.steps[i][0] == "choice")]

    def variables_in_memory(self):
        """Return the line numbers of loads that the rules treat as SSE variables.
        These include loads shared by several uses and loads from a local variable or field
        after a store to the same address. The two cases have different exceptions below."""
        f, shared = self.f, set()
        for i, line in enumerate(f.lines):
            m = LOADED.match(line)
            if m and len(f.uses.get(m.group(1), ())) > 1:
                place = f.lines[f.defined.get(m.group(2), 0)]
                reads = [u for u in f.uses[m.group(1)] if f.block[u] == f.block[i]]
                # Two kinds of loads do not count. What PORT_ROUNDED reads from the stack the float unit left there itself.
                # A global variable with a store ahead of its second use is read again by the console, where clang sees
                # that the store went elsewhere.
                again = ("ptr @" in line or "ptr @" in place) and len(reads) > 1 and any(
                    f.lines[k].startswith("  store ") for k in range(i, reads[1]))
                if " = alloca " not in place and not again:
                    shared.add(i)
        # A part of a variable on the stack that is written and read is a variable of SSE; not so one that an assembly block
        # names.
        written_at = {}
        for i, line in enumerate(f.lines):
            m = STORE.match(line)
            if m and on_the_stack(f, m.group(2)):
                written_at.setdefault(m.group(2), i)
        for i, line in enumerate(f.lines):
            m = LOADED.match(line)
            if m and written_at.get(m.group(2), i) < i:
                shared.add(i)
        return shared

    def held(self):
        """Return the lines that the float unit computes, and those of its results that are stored for SSE to read.
        Each round chooses a unit for every expression. Another round follows if this one finds a new result to store
        or a new variable that only the float unit reads."""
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
        """Return the lines of the expression that ends at line root, and what it starts from: the kind of value by the line that
        gives it and the line that uses it."""
        f = self.f
        lines, todo = {root}, [root]
        while todo:
            for x in f.operands(todo.pop()):
                d = f.defined.get(x)
                if d is not None and d not in lines and f.block[d] == f.block[root] and self.arithmetic(d) and self.once(d):
                    lines.add(d)
                    todo.append(d)
        return lines, {(d, i): self.start(d, i, root) for i in lines for d in map(f.defined.get, f.operands(i))
                       if d is not None and d not in lines}

    def start(self, d, i, root):
        """Return what kind of value line d gives to line i of the expression that ends at root.
        "fresh" means a source has one use and its result stays on the float unit until line i.
        "float unit" covers the other results in self.unit from the same block. This includes a source
        whose result cannot stay on the unit until line i.
        "sse" means SSE has the value at hand. None means the value does not affect the choice."""
        f, here = self.f, self.f.block[d] == self.f.block[root]
        if d in self.unit and here:
            return "fresh" if d in self.sources and self.once(d) and reaches(f, d, i) else "float unit"
        if not here and self.reads_stored_field(i):
            return None
        if (self.arithmetic(d) or self.joined(d)) and d not in self.on:
            return "sse" if here or not self.left_in_memory(d) else None
        # What the float unit made, or what was loaded for several uses, counts as SSE's in its own block, and in a loop
        # that does not go through that block. Any other block reads it from memory, as it does a parameter.
        if (self.arithmetic(d) or d in self.sources or d in self.shared or d in f.rounded) and (
                here or f.block[root] in f.loops(f.block[d], False)):
            return "sse"
        return None

    def left_in_memory(self, d):
        """whether the console leaves the value that SSE gave line d in memory for the other basic blocks: a field of a record, or
        a variable that is widened to double somewhere, as for a root"""
        f = self.f
        return self.arithmetic(d) and (FIELD in f.steps[d][1].group(1) or any(
            f.steps.get(u, ("",))[0] == "widen" for u in f.reads(d)))

    def reads_stored_field(self, i):
        """Does line i have the mark for a field read and an operand on the float unit?
        Behind a branch the rule treats the field as available in memory."""
        f = self.f
        kind, m = f.steps.get(i, ("", None))
        return kind == "binary" and float_order.READS_FIELD in m.group(3) and any(
            f.defined.get(x) in self.unit for x in f.operands(i))

    @staticmethod
    def starts_in_sse(starts, in_memory):
        """Return true if some start of the expression is a value that SSE has at hand and the float unit cannot read from memory.
        in_memory(d, k) tells whether line k can read the value that line d gives from there."""
        return any(kind == "sse" and not in_memory(d, k) for (d, k), kind in starts.items())

    def is_stored(self, d, k):
        """whether the result of line d has been stored ahead of line k: in a variable of the function only if a branch lies between,
        since SSE has it at hand until then"""
        f, name = self.f, RESULT.match(self.f.lines[d]).group(1)
        places = [m.group(2) for m in map(STORE.match, f.lines[d:k]) if m and m.group(1) == name]
        return self.arithmetic(d) and any(f.block[d] != f.block[k] or not on_the_stack(f, place) for place in places)

    def has_memory_source(self, d, k, eligible):
        """Return true if line k can use a store, a branch variable or an eligible shared load of line d."""
        return self.is_stored(d, k) or bool(self.joined(d)) or d in self.shared and eligible()

    def lies_in_memory(self, d, k):
        """Return true if line k finds the value of line d in memory when choosing a unit for a variable.
        A load from a local record that clang split into separate values (.sroa.) belongs to SSE."""
        return self.has_memory_source(d, k, lambda: ".sroa." not in RESULT.match(self.f.lines[d]).group(1))

    def can_be_read(self, d, k):
        """Return true if the float unit can read the value of line d from memory at line k.
        It can reread a field, global or parameter directly. A local copy belongs to SSE."""
        f = self.f
        return self.has_memory_source(d, k, lambda: not any(
            f.steps[u][0] == "binary" and OF_A_COPY in f.steps[u][1].group(1) for u in f.reads(d)))

    def is_on_the_unit(self, i, starts, ends_in_variable):
        """Return true if the float unit computes the expression that ends at line i and has these starts (expression).
        ends_in_variable is true when the result goes into a variable that SSE may hold."""
        kinds = set(starts.values())
        if i in self.only or "fresh" in kinds:
            return True
        if ends_in_variable:
            return False
        if self.begins_on_the_unit(i, starts):
            # (the unit reads back what it has stored for SSE itself)
            return not self.starts_in_sse(starts, lambda d, k: d in self.stored or self.can_be_read(d, k))
        if "float unit" not in kinds:
            return False
        # If it reads the unit's numbers twice, or goes to memory itself, it reads the fields there too that SSE has at hand.
        twice = list(starts.values()).count("float unit") > 1
        return not self.starts_in_sse(starts, self.can_be_read if twice or self.goes_to_memory(i) else self.is_stored)

    def begins_on_the_unit(self, i, starts):
        """Return true if the expression that ends at line i, with these starts, begins in the source with a variable of the
        float unit. A stored one counts too, since the unit can read it back.
        Return false if none of its numbers is the unit's from its own basic block, or if all are the unit's: a product of
        two stored variables, for example, is SSE's."""
        f, given = self.f, {d for d, _ in starts}
        of_the_unit = given & (self.unit | self.stored)
        if given == of_the_unit or all(f.block[d] != f.block[i] for d in of_the_unit):
            return False
        # Go down the steps that begin with a variable to one that reads a number of the unit. The optimizer may have swapped
        # the sides of a step, so either side counts.
        step = i
        while step is not None and BEGINS_WITH_VARIABLE in f.steps[step][1].group(1):
            sides = [d for d in map(f.defined.get, f.operands(step)) if d is not None]
            if of_the_unit.intersection(sides):
                return True
            step = next((d for d in sides if self.arithmetic(d) and
                         BEGINS_WITH_VARIABLE in RESULT.match(f.lines[d]).group(1)), None)
        return False

    def settle(self, i, ends_in_variable):
        """Choose which unit computes the expression ending at line i.
        Mark the expression's lines when the float unit computes it. If SSE computes it, record
        which inputs from the float unit need a store."""
        lines, starts = self.expression(i)
        if self.is_on_the_unit(i, starts, ends_in_variable):
            self.put_on_the_unit(lines)
        else:
            self.to_sse.update(d for d, _ in starts if d in self.unit and self.f.block[d] == self.f.block[i])

    def put_on_the_unit(self, lines):
        """these lines are worked out on the float unit"""
        self.on |= lines
        self.unit |= lines - self.stored

    def takes_from_the_unit(self, i):
        """Whether line i is an unrounded return, a widening to double, a root or its like, a step narrowed from double, or a
        number cut on the float unit"""
        kind = self.f.steps[i][0]
        if kind == "return":
            return not self.f.rounds_result
        return kind == "widen" or kind == "intrinsic" and i in self.sources or self.f.narrowed(i) or self.f.cut_on_the_unit(i)

    def goes_to_memory(self, i):
        """whether the console stores the variable of line i as soon as it is made: only other basic blocks read it, or the place
        where the arms of a branch meet, for one that is set in an arm"""
        return not any(self.f.used_in_block(i, u) for u in self.f.reads(i))

    def settle_steps(self):
        """Choose the unit for each expression that ends in a variable, a comparison, a conversion, a return or a root."""
        f = self.f
        for i in sorted(f.steps):
            kind = f.steps[i][0]
            if self.arithmetic(i) and not self.once(i):
                self.settle(i, ends_in_variable=not self.goes_to_memory(i))
            elif self.takes_from_the_unit(i):
                # The float unit works out what line i takes. The exception is a number that two roots or sines take
                # (asked). It is a variable, so settle decides if it starts from a value of SSE.
                operand = f.operands(i)[0]
                d = f.defined.get(operand)
                if kind == "widen" and operand in f.asked and d in f.steps and self.arithmetic(d) and \
                        "sse" in self.expression(d)[1].values():
                    self.settle(d, ends_in_variable=False)
                    continue
                self.put_on_the_unit(self.expression(i)[0] - {i})
                continue
            if not self.arithmetic(i):
                ends = [d for d in map(f.defined.get, f.operands(i)) if d is not None and self.arithmetic(d) and self.once(d)]
                on_the_unit = kind == "compare" and self.compares_on_the_unit(i, ends)
                for d in ends:
                    if on_the_unit:
                        self.put_on_the_unit(self.expression(d)[0])
                    else:
                        self.settle(d, ends_in_variable=False)

    def compares_on_the_unit(self, i, ends):
        """whether comparison i is made on the float unit, with both its sides: the source compares doubles, or one side is a value
        of the unit. ENDS: the sides that are expressions"""
        f, sides = self.f, self.f.operands(i)
        return any(IN_DOUBLES in x for x in sides) or any(
            self.is_on_the_unit(d, self.expression(d)[1], ends_in_variable=False) for d in ends) or \
            any(d in self.unit and f.used_in_block(d, i) for d in map(f.defined.get, sides))

    def settle_other_ends(self):
        """Choose the unit for each expression that ends in a store, a call or a vector."""
        f = self.f
        for i, line in enumerate(f.lines):
            if i and (i not in f.steps or i in f.merged):
                m = STORE.match(line)
                for x in set(TOKEN.findall(line)):
                    d = f.defined.get(x)
                    if d is not None and d in f.steps and self.arithmetic(d) and self.once(d):
                        self.settle(d, ends_in_variable=bool(m) and self.read_again(i, m.group(2)))

    def read_again(self, i, place):
        """whether the store of line i gives a part of a variable of the function a value that is read back in the same basic
        block: then it is a variable of SSE"""
        f = self.f
        return on_the_stack(f, place) and any(m and m.group(2) == place and f.block[k] == f.block[i]
                                              for k, m in enumerate(map(LOADED.match, f.lines[i:]), i))

    def variables_of_the_unit(self):
        """Find more variables for the float unit to compute. All their local uses must be on
        the float unit or convert the value to double. For arithmetic, check that the expression
        needs no value held only in SSE. For a variable set by branches, check that the float
        unit supplies at least one of the incoming values."""
        f, widens = self.f, lambda u: self.f.steps.get(u, ("",))[0] == "widen"
        # the variables that a single line gives: loads from variables_in_memory and arithmetic not on the unit yet
        variables = self.shared | {i for i in f.steps if self.arithmetic(i) and not self.once(i) and i not in self.on}
        more = set()
        for i in variables - self.only:
            beside = [u for u in f.reads(i) if f.used_in_block(i, u)]
            if beside and all(u in self.on or widens(u) for u in beside) and (
                    i in self.shared or not self.starts_in_sse(self.expression(i)[1], self.lies_in_memory)):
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
    base = function.base_pointer(place)
    line = function.lines[function.defined.get(base, 0)]
    return " = alloca " in line and not any(" asm " in function.lines[u] for u in function.uses.get(base, ()))
