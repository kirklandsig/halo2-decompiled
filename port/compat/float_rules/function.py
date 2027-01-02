"""This part of the compiler pass in __init__.py tracks control flow and the lifetime of values in one LLVM function.

Start with Function.__init__. It records each line's basic block and where each value is defined and used.
part and sink change which block the rounding rules assign to a line. written_block keeps the original assignment.
Start with live_range to see how the rules follow a value across blocks. A phi picks a value according to which
block control comes from."""

import re

from float_rules.forms import (
    BINARY, BLOCK_END, CALL, CALLEE, CHOICE, COMPARE, DOUBLED, EDGE, EDGES, FIELD, FROM_INTEGER, INTRINSIC, IN_DOUBLE, IN_PLACE,
    JOINED_BITS, LABEL, LIBRARY, LOW_BYTE, MATHS, MERGED, NARROW, NEGATE, PART, PHI, PLACE, RESULT, RETURN, SHIFTED, TOKEN,
    TO_INTEGER, TURNS, TWO_WAYS, WIDEN, gives_rounded, is_call, is_vector_root, plain)


class Function:
    """One function in LLVM's text form: its lines, the basic block each lies in, and what defines and uses each value."""

    def __init__(self, lines, in_place=IN_PLACE, divisors=(), whole=True):
        self.lines = lines
        self.divisors = divisors     # divisors marked for possible sharing of an inverse
        self.asked = ()              # and those of which a root or a sine was taken twice
        self.block = []          # by line: the number of its basic block. part() and sink() move single lines to another
        self.labels = {}         # by label: the number of the block that it begins
        self.stores = []         # by line: does it make the console store what lies on the float unit (a call)
        self.stores_far = []     # and what has to last over a branch as well
        number = 0
        head = lines[0]
        for i, line in enumerate(lines):
            m = LABEL.match(line)
            if m and i:
                number += i > 1      # the first label belongs to the head
                self.labels[m.group(1).strip('"')] = number
            self.block.append(number)
            called = is_call(line)
            if called:
                callee = CALLEE.search(line)
                called = not (callee and callee.group(1).strip('"') in in_place)
            self.stores.append(called)
            self.stores_far.append(called or is_vector_root(line))
        # written_block: by line, the block in which it stands in the text. The blocks that part() adds count from block_count on
        self.block_count, self.written_block, self.whole = number + 1, list(self.block), whole
        # the blocks that end in a conditional branch or a switch
        self.forks = {self.block[i] for i, line in enumerate(lines) if line.startswith(("  br i1 ", "  switch "))}
        self.defined, self.uses = {}, {}
        self.bypass_paths = {}   # (start, block to avoid) -> whether a path leads past that block
        self.loop_blocks = {}    # (block to avoid, long loops only) -> blocks on those loops
        self.arguments = set(TOKEN.findall(head[head.index("("):])) if "(" in head else set()
        self.steps = {}          # line -> (kind, match). "from" makes a float of an integer, "to" an integer of a float
        for i, line in enumerate(lines[1:], 1):
            found = TOKEN.findall(line)
            m = RESULT.match(line)
            if m:
                self.defined[m.group(1)] = i
                found = found[1:]
            if DOUBLED.match(line):
                found = found[:1]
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
        # When both arms end with a store to the same place, clang moves the store to the join and selects the value
        # with a phi. Its name distinguishes it from a source variable. It counts as a store in each arm.
        self.merged = {i for i, (kind, m) in self.steps.items() if kind == "phi" and MERGED.search(plain(m.group(1))) and
                       all(re.match("  store float ", lines[u]) for u in self.uses.get(m.group(1), ()))}

    def reads(self, i):
        """The lines that use the value of line i."""
        m = RESULT.match(self.lines[i])
        return self.uses.get(m.group(1), []) if m else []

    def base_pointer(self, pointer):
        """Follow field and array addresses back to the pointer they were computed from."""
        while True:
            m = PLACE.match(self.lines[self.defined.get(pointer, 0)])
            if not m or m.group(1) != pointer:
                return pointer
            pointer = m.group(2)

    def phi_sources(self, line, name):
        """Return the predecessor blocks that supply name to the phi on this line."""
        return [self.labels.get(plain(label), 0) for value, label in EDGE.findall(self.lines[line]) if value == name]

    def used_in_block(self, i, use):
        """Does line use read the value of line i in the basic block where it is made"""
        kind = self.steps.get(use, ("",))[0]
        if use in self.merged:
            # (the store stands in the arm that the value comes from; an arm with nothing else in it clang has folded away)
            name = RESULT.match(self.lines[i]).group(1)
            sources = self.phi_sources(use, name)
            return all(b == self.block[i] and b not in self.forks for b in sources)
        return self.block[use] == self.block[i] and kind != "phi" and (kind != "choice" or self.whole)

    def part(self):
        """Assign separate block numbers to operations from branches that clang folds into a select.
        An arithmetic operation of the source used only by selects gets its own block.
        Other arithmetic of the source used only in that block joins it.
        This changes the rounding analysis and leaves the LLVM instructions in place."""
        number = self.block_count
        for i in sorted(self.steps, reverse=True):
            kind, m = self.steps[i]
            if kind == "choice" or not self.of_the_source(i):
                continue
            uses = self.uses.get(m.group(1), ())
            if uses and all(self.steps.get(u, ("",))[0] == "choice" for u in uses):
                self.block[i] = number
                number += 1
            elif uses and len({self.block[u] for u in uses}) == 1 and self.block[uses[0]] >= self.block_count:
                self.block[i] = self.block[uses[0]]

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
                if d in self.steps or MATHS.match(self.lines[d]) or IN_DOUBLE.match(self.lines[d]):
                    seen.add(d)
                    todo.append(d)
        return False

    def from_call(self, i):
        """Is the value of line i made of what a call has returned in the same basic block, through steps used only once"""
        for name in self.operands(i):
            definition = self.defined.get(name)
            if definition not in self.steps or self.block[definition] != self.block[i]:
                continue
            if self.steps[definition][0] == "call":
                return True
            if len(self.uses[name]) == 1 and self.from_call(definition):
                return True
        return False

    def sink(self):
        """Assign an eligible operation to the block of its only use when the console computes it there.
        For ordinary arithmetic, some path from the original block must bypass the block that uses it.
        Roots, sines and similar operations do not need that path. Clang leaves the call in its original
        block. The console also calls the functions of LIBRARY in their original block. An operation
        that the source stores in a field stays with its store.
        An operation that starts from a number in memory also stays if a store, or a call that clears the float unit, lies
        ahead of its use. No operation moves to a phi, or into a loop that leaves out its original block."""
        for i in sorted(self.defined.values(), reverse=True):
            reads = self.reads(i)
            if len(reads) != 1 or self.block[reads[0]] == self.block[i] or LIBRARY.match(self.lines[i]) or not (
                    MATHS.match(self.lines[i]) or self.steps.get(i, ("call",))[0] not in
                    ("call", "phi", "choice", "compare", "to", "return") and FIELD not in self.steps[i][1].group(1)):
                continue
            to = self.block[reads[0]]
            if self.from_memory(i) and any(self.stores[k] or self.lines[k].startswith("  store ") for k in range(i, reads[0])):
                continue
            if self.steps.get(reads[0], ("",))[0] == "phi" or " = phi " in self.lines[reads[0]] or to >= self.block_count:
                continue
            if to not in self.loops(self.block[i], False) and (MATHS.match(self.lines[i]) or
                                                                 self.leads_past(self.block[i], to)):
                self.block[i] = to

    def leads_past(self, start, to):
        """Return true if a path avoids block to and reaches the function's end or returns to start.
        A path back to start must pass through at least one other block."""
        if (start, to) not in self.bypass_paths:
            successors = {}
            for b, before in enumerate(self.predecessors()):
                for source in before:
                    successors.setdefault(source, set()).add(b)
            seen, todo, past = {start, to}, [start], False
            while todo and not past:
                b = todo.pop()
                past = b not in successors or start in successors[b] and b != start
                todo += successors.get(b, set()) - seen
                seen |= successors.get(b, set())
            self.bypass_paths[start, to] = past
        return self.bypass_paths[start, to]

    def loops(self, outside, long=True):
        """Return the blocks on loops that avoid block outside.
        If long is true, skip loops that the console's compiler appears to unroll because they run a
        small, fixed number of times. The pass estimates this by looking for a comparison against
        1 through 8 in the blocks reached while following predecessors."""
        if (outside, long) not in self.loop_blocks:
            predecessors, found = self.predecessors(), set()
            for b in range(self.block_count):
                seen, todo = set(), [b]
                while todo:
                    for source in predecessors[todo.pop()] - seen - {outside}:
                        seen.add(source)
                        todo.append(source)
                if b in seen and not (long and any(self.block[i] in seen and TURNS.match(line)
                                                   for i, line in enumerate(self.lines))):
                    found.add(b)
            self.loop_blocks[outside, long] = found
        return self.loop_blocks[outside, long]

    def predecessors(self):
        """Return, by basic block, the set of blocks that branch to it on the console.
        A switch also lists targets on its case lines, which begin with four spaces and an integer type.
        An invoke lists its targets on its second line after "to label". short_cuts adds the branches clang folded."""
        predecessors = [set() for _ in range(self.block_count)]
        for i, line in enumerate(self.lines):
            if re.match(r"  (?:br|switch|indirectbr|invoke) ", line) or line.startswith("    i") or "to label" in line:
                for target in re.findall(r"label %(\"[^\"]*\"|[-\w$.]+)", line):
                    t = self.labels.get(target.strip('"'))
                    if t is not None:
                        predecessors[t].add(self.block[i])
        for block, arm in self.short_cuts():
            predecessors[arm].add(block)
        return predecessors

    def short_cuts(self):
        """Yields (block, arm) for each part of a condition that decides it alone: of (a || b) the console goes to the arm without
        a look at b if a holds. clang combines the parts. source_form.branches() ends a block after each one."""
        for i, line in enumerate(self.lines):
            if " = fcmp " not in line or not BLOCK_END.match(self.lines[i + 1]):
                continue
            name, kind = RESULT.match(line).group(1), None
            while True:
                uses = set(self.uses.get(name, ()))
                if len(uses) != 1:
                    break
                user = self.lines[uses.pop()]
                part = PART.match(user)
                if not part:
                    ways = TWO_WAYS.match(user)
                    arm = self.labels.get(ways.group(kind).strip('"')) if ways and kind else None
                    if arm is not None:
                        yield self.block[i], arm
                    break
                joined = part.group(2) or ("or" if "i1 true" in user else "and")
                if kind not in (None, joined):
                    break
                name, kind = part.group(1), joined

    def live_range(self, i):
        """Where the value of line i is live beyond the basic block that makes it: the blocks it is live into, those it is live
        out of, and the edges (from, to) on which a phi takes it over."""
        name, predecessors, live_in, todo = RESULT.match(self.lines[i]).group(1), self.predecessors(), set(), []
        given = set()
        for u in self.reads(i):
            if self.steps.get(u, ("",))[0] == "phi":
                sources = self.phi_sources(u, name)
                todo.extend(sources)
                given.update((b, self.block[u]) for b in sources)
            elif self.block[u] < self.block_count and self.block[u] != self.block[i]:
                live_in.add(self.block[u])
                todo += predecessors[self.block[u]]
        live_out = set()
        while todo:
            b = todo.pop()
            if b not in live_out:
                live_out.add(b)
                if b != self.block[i]:
                    live_in.add(b)
                    todo += predecessors[b]
        return live_in, live_out, given

    def dropped(self, i):
        """The edges (from, to) on which the value of line i dies: it is live out of the first block and not into the second, so
        the float unit would have to throw it away there. Skip edges that give the value to a phi.
        Also skip edges into blocks that give the same phi a different value."""
        live_in, live_out, given = self.live_range(i)
        predecessors = self.predecessors()
        name = RESULT.match(self.lines[i]).group(1)
        set_again = {self.labels.get(plain(label), 0) for u in self.reads(i) if self.steps.get(u, ("",))[0] == "phi"
                     for x, label in EDGES.findall(self.lines[u]) if x != name}
        return [(b, to) for to in range(self.block_count) if to not in live_in and to not in set_again
                for b in predecessors[to] if b in live_out and (b, to) not in given]

    def outlives(self, i, k):
        """Is the value of line i still live somewhere when that of line k, which lies below it on the unit's stack, has to go: at
        its last use, or thrown away"""
        (live_in, live_out, given), (under_in, under_out, _), home = self.live_range(i), self.live_range(k), self.block[i]
        if any(to in live_in or (b, to) in given for b, to in self.dropped(k)):
            return True
        for b in ({home} | under_in) & ({home} | live_in) - under_out:
            uses = [u for u in self.reads(k) if self.block[u] == b and (u > i or b != home) and
                    self.steps.get(u, ("",))[0] != "phi"]
            if uses and (b in live_out or any(u > max(uses) and self.block[u] == b and self.steps.get(u, ("",))[0] != "phi"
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

    def narrowed(self, i):
        """Is line i a step that the source does in double, (real)(1.0 / x): clang does it in float where that gives the same
        number, and leaves it the name of the cast"""
        kind, m = self.steps[i]
        return kind == "binary" and self.of_the_source(i) and plain(m.group(1)).startswith("conv")

    def cut_on_the_unit(self, i):
        """Return whether line i converts a float that the float unit truncates.
        That holds for a conversion to an unsigned number. The source can also write (long)x and keep the result in an
        unsigned number, where clang writes a signed conversion. Such a one shows by its uses: only the low byte is read, or
        the number is a part of a color. A part must have clang's name for a cast in the source (conv). Under another name
        clang has moved it into an arm of a branch. The source then truncates a variable that the arms have set and rounded."""
        kind, m = self.steps[i]
        if kind != "to" or m.group(2) == "fptoui":
            return kind == "to"
        name, uses = m.group(1), [self.lines[u] for u in self.reads(i)]
        return bool(uses) and all(LOW_BYTE.match(line) for line in uses) or \
            plain(name).startswith("conv") and self.joined_with_others(name)

    def joined_with_others(self, number):
        """Return whether an integer is used only to build larger ones from several parts, as in alpha << 24 | red << 16."""
        uses = [self.lines[u] for u in self.uses.get(number, ())]
        shifted = [m and m.group(1) for m in map(SHIFTED.match, uses)]
        return bool(uses) and all(JOINED_BITS.match(line) or name and self.joined_with_others(name)
                                  for line, name in zip(uses, shifted))

    def operands(self, i):
        """Return the floats that step i works with, as names or numbers in the order of the text.
        A choice gives its two values without the condition. A phi, a call, a float made from an integer and a narrowed
        double give an empty list."""
        kind, m = self.steps[i]
        if kind in ("binary", "compare", "choice"):
            return [m.group(4), m.group(5)]
        if kind == "negate":
            return [m.group(4)]
        if kind == "intrinsic":
            return [re.sub(r"^float (?:\w+ )*(?=[%\d.+-])", "", part.strip()) for part in m.group(5).split(",")]
        if kind in ("widen", "to"):
            return [m.group(3)]
        if kind == "return":
            return [m.group(1)]
        return []


def dominators(count, predecessors):
    """By basic block: its dominators, the blocks that every path to it goes through, itself among them."""
    every = set(range(count))
    over = [every if predecessors[b] else {b} for b in range(count)]
    over[0] = {0}
    changed = True
    while changed:
        changed = False
        for b in range(1, count):
            if predecessors[b]:
                now = set.intersection(*(over[p] for p in predecessors[b])) | {b}
                if now != over[b]:
                    over[b], changed = now, True
    return over
