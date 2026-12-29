"""This part of the compiler pass in __init__.py decides when the console stores a float and rounds it.
The float unit keeps values on a stack. The decision depends on which values are still needed and in what order.

Start with lasting for the values available at each block boundary. Then read in_memory for the values that
must be stored and the uses that can still read them unrounded. For files without SSE arithmetic, read_back
also checks when an update to a field forces the game to read it again from memory."""

import re

from float_rules.forms import EDGE, EDGES, FIELD, IN_DOUBLE, LIBRARY, LOADED_PLACE, MATHS, NAME, STORE


def find_expression_end(f, i):
    """Follow single uses in the same block to the last line of the expression containing line i."""
    while i in f.steps:
        reads = f.reads(i)
        if len(reads) != 1 or not f.used_in_block(i, reads[0]):
            break
        i = reads[0]
    return i


def resolve_stack(f, on, values, across_blocks, memory, whole):
    """Add to memory the values that cannot wait on the stack while other values are used or discarded.
    Pass values in order of increasing line number. across_blocks contains the values that another
    basic block uses. whole is true for files without SSE arithmetic. Only those files use the
    extra rules for variables updated in place and sums stored in fields."""
    last_local_use = {i: max((u for u in f.reads(i) if f.used_in_block(i, u)), default=i) for i in values}
    # a variable that an arm works on in place (t *= x) and that is live behind it lies at the bottom on every path
    carried = carried_on(f, on, memory) if whole else set()
    memory |= summed_in_field(f, on) if whole else set()
    for n, i in enumerate(values):
        if i in memory or f.steps[i][0] == "phi" or i in carried:
            continue
        # the values below that of line i on the stack that are still needed behind it
        earlier = [k for k in values[:n] if k not in memory and k not in carried and f.block[k] == f.block[i]
                   and (k in across_blocks or last_local_use[k] > i)]
        use_blocks = {f.block[u] for k in [i] + [k for k in earlier if k in across_blocks]
                      for u in f.reads(k) if not f.used_in_block(k, u)}
        # Another block uses line i, and a value below it has to go first. This matters if more than one other block reads
        # these values, or if one of those below is used in this block alone. Store the result of line i unless all the
        # values below it are also used across blocks, line i reads them all, and its first operand is not another
        # value on the float unit. In that case store the values below it instead.
        if (i in across_blocks and any(f.outlives(i, k) for k in earlier)
                and (len(use_blocks) > 1 or not across_blocks.issuperset(earlier))):
            from_it = [k for k in earlier if k in across_blocks and i in f.reads(k) and
                       f.defined.get(f.steps[i][1].group(4)) not in on - {k}]
            memory |= set(from_it) if from_it and len(from_it) == len(earlier) else {i}
        elif i not in across_blocks:
            # Only this block uses line i, and a value k below it has its last use first, in another expression. Line i is
            # stored if a third value that is still needed lies below k. It is also stored if one lies above k and the last
            # use of k does not read line i too.
            for k in earlier:
                end_k, end_i = last_local_use[k], last_local_use[i]
                if k in across_blocks or end_k >= end_i or find_expression_end(f, end_k) == find_expression_end(f, end_i):
                    continue
                others = [q for q in earlier if q != k and (q in across_blocks or last_local_use[q] > end_k)]
                with_top = f.steps[i][1].group(1) in f.operands(end_k) if end_k in f.steps else False
                if (any(q > k for q in others) and not with_top) or any(q < k for q in others):
                    memory.add(i)
                    break


def find_unrounded_uses(f, on, memory, copied, lasts):
    """Return (line, use) for each use that can read the value of that line from the float unit, even just after a store.
    lasts(i, u) tells whether the value of line i is still on the unit at line u (in_memory).
    COPIED: the fields of records that the source copies as a whole."""
    direct = set()

    def opens_sum(i, u):
        """Return true if line u fits the pattern for the first square in a sum of squares.
        The console starts with the last value computed, wherever its square appears in the source.
        The rule looks for two uses of that value as the operands of u. It does not check the
        operation itself."""
        squared = u in on and f.operands(u) == [f.steps[i][1].group(1)] * 2
        return squared and not any(f.stores[i + 1:u]) and all(
            find_expression_end(f, k) == find_expression_end(f, u)
            and (len(set(f.operands(k))) == 1 or f.steps[k][1].group(2) == "fadd")
            for k in range(i + 1, u) if k in f.steps)

    for i in on - f.rounded:
        reads = f.reads(i)
        if i not in memory:
            direct.update((i, u) for u in reads if lasts(i, u))
            continue
        # The store leaves the value on the unit for a step right behind it that begins with it, and up to a second store.
        near = [u for u in reads if u > i and f.used_in_block(i, u)]
        if not near or any(f.stores[i + 1:near[0]]):
            continue
        copy = next((u for u in near if STORE.match(f.lines[u])), None)
        if copy is not None and i not in copied and not any(u in f.steps and u not in on for u in near if u < copy):
            direct.update((i, u) for u in near if u < copy)
        # (its own store may stand between, but not for a comparison: that reads the stored one)
        u = next((u for u in near if u != copy), near[0])
        between = [k for k in range(i + 1, u) if k != copy or f.steps.get(u, ("",))[0] == "compare"]
        if begins(f, i, u, on, memory) and not any(k in on or f.stores[k] or MATHS.match(f.lines[k]) or
                                           IN_DOUBLE.match(f.lines[k]) or f.lines[k].startswith("  store ") for k in between):
            direct.add((i, u))
        direct.update((i, u) for u in near if opens_sum(i, u))
    return direct


def in_memory(function, on, stored, availability):
    """Return the lines whose results are stored and the (line, use) pairs that still see an unrounded result.
    The float unit is a stack. A value can wait there while only the unit reads it, no function is called
    and no earlier value is needed first. The entry and exit sets from lasting cover calls across blocks.
    stored is the second result of held in on_the_unit.py: None for a file without SSE. availability is what lasting
    returns."""
    f, memory = function, set(stored or ()) | function.rounded
    before, after = availability
    whole = stored is None
    first = {}
    for i, b in enumerate(f.written_block):
        first.setdefault(b, i)

    def lasts(i, u):
        """is the value of line i still on the unit at line u"""
        # (a function of the C library takes from the unit only what the same basic block has made)
        if (f.block[i] != f.block[u] or f.steps[i][0] == "phi") and any(LIBRARY.match(f.lines[c]) for c in f.reads(u)):
            return False
        if f.used_in_block(i, u):
            return reaches(f, i, u)
        name = f.steps[i][1].group(1)
        kind = f.steps.get(u, ("",))[0]
        # A phi reads the value at the end of each predecessor that supplies it.
        ends = f.phi_sources(u, name) if kind == "phi" else [f.block[u]]
        if any(b != f.block[i] and b in f.loops(f.block[i]) for b in ends):
            return False
        if kind == "choice" and not whole:
            return u in on and (f.block[i] == f.block[u] or f.block[i] >= f.block_count) and reaches(f, i, u)
        if kind == "phi":
            return (whole or u in on) and all(name in after[b] for b in ends)
        block = f.block[u]
        return (block < f.block_count and name in before[block] and not any(f.stores_far[first[block]:u])
                and (whole or u in on or kind in ("widen", "return")))

    # the results that have to wait: used more than once, or in another basic block
    values = []
    for i in sorted(on):
        reads = f.reads(i)
        if len(reads) > 1 or reads and not f.used_in_block(i, reads[0]):
            values.append(i)
    memory |= {i for i in values if not all(lasts(i, u) for u in f.reads(i))}
    # The fields of a record that the source copies as a whole: they are read from memory, for the copy too. (If the record lies
    # in memory itself, the store to the field comes first, and the value stays on the unit.)
    fields = {i: [bool(STORE.match(f.lines[u])) for u in f.reads(i)] for i in values if FIELD in f.steps[i][1].group(1)}
    copied = {i for i, stores in fields.items() if any(stores) and not stores[0]}
    memory |= copied
    across_blocks = {i for i in values if any(not f.used_in_block(i, u) for u in f.reads(i))}
    # a value other than a phi is stored if the float unit must discard it on two or more edges
    memory |= {i for i in across_blocks - memory if f.steps[i][0] != "phi" and len(f.dropped(i)) > 1}
    # a field that lies in memory is read from there behind a branch
    memory |= {i for i in across_blocks if fields.get(i, [False])[0]}
    # a variable that lies in memory while a loop runs: its new value goes there, and what follows the loop reads it there
    if whole:
        for phi in on:
            if f.steps[phi][0] == "phi" and not all(lasts(phi, u) for u in f.reads(phi)):
                memory |= turned(f, phi) & across_blocks
    resolve_stack(f, on, values, across_blocks, memory, whole)
    return memory, find_unrounded_uses(f, on, memory, copied, lasts)


def turned(function, phi):
    """The values that a loop's variable, the phi of line PHI, takes for the next turn."""
    inside = function.loops(-1)
    return {i for i in (function.defined.get(x) for x, _ in EDGE.findall(function.lines[phi]))
            if i is not None and i > phi and function.block[i] in inside and function.block[phi] in inside}


def carried_on(function, on, memory):
    """The values of the variables that an arm of a branch works on in place, and the results of that: one phi reads both."""
    f, out = function, set()
    for u, step in f.steps.items():
        if step[0] != "phi" or u not in on:
            continue
        own = {f.defined.get(x) for x, _ in EDGE.findall(f.lines[u])} - {None}
        for i in own & on - memory:
            steps, todo = {i}, [i]           # the expression that ends at line i
            while todo:
                for x in f.operands(todo.pop()):
                    d = f.defined.get(x)
                    if d is not None and d not in steps and f.block[d] == f.block[i] and len(f.reads(d)) == 1 and d in f.steps:
                        steps.add(d)
                        todo.append(d)
            before = {k for k in own if k != i and steps & set(f.reads(k))}
            if before:
                out |= {i} | before & on - memory
    return out


def summed_in_field(function, on):
    """The values that a loop adds up in a field (field += number): the console reads the field again in each turn. clang reads it
    once and carries the sum along. A variable that is stored in each turn looks the same, but it does not start from the
    field that it is stored in."""
    f, out, turning = function, set(), function.loops(-1)
    for u, step in f.steps.items():
        if step[0] != "phi" or f.block[u] not in turning:
            continue
        edges = EDGES.findall(f.lines[u])
        for x, _ in edges:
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
        # With SSE, a > b puts b on the unit first. Without SSE it puts a there first.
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
    """Within one basic block: is the value of line i still on the float unit at line use"""
    f = function
    if not any(f.stores[i + 1:use]):
        return True
    # the rule lets the compiler work out a value used once after the call unless it starts from a load,
    # is itself a call or reads an earlier call's result in the same block directly or through single-use steps
    return f.steps[i][0] != "call" and len(f.reads(i)) == 1 and not f.from_memory(i) and not f.from_call(i)


def lasting(function, on):
    """Returns the sets of values that can still be on the float unit at the start and end of each basic block.
    A value must reach the start on every incoming path. Calls other than those treated as written in place
    and vector square roots clear the values that could cross a branch. in_memory then checks which values
    the compiler has to store for other reasons."""
    f = function
    before = [set() for _ in range(f.block_count)]
    after = [set() for _ in range(f.block_count)]
    predecessors = f.predecessors()
    made, wiped = [set() for _ in range(f.block_count)], [False] * f.block_count
    for i, line in enumerate(f.lines):
        b = f.block[i]
        if f.stores_far[i]:
            made[b].clear()
            wiped[b] = True
        if i in on and b < f.block_count:         # (an arm that part() made leads nowhere but to its choice)
            made[b].add(f.steps[i][1].group(1))
    every = set().union(*made) if made else set()
    for b in range(f.block_count):
        before[b] = set(every) if predecessors[b] else set()
        after[b] = made[b] | (set() if wiped[b] else before[b])
    changed = True
    while changed:
        changed = False
        for b in range(f.block_count):
            if not predecessors[b]:
                continue
            now = set.intersection(*(after[p] for p in predecessors[b]))
            if now != before[b]:
                before[b] = now
                out = made[b] | (set() if wiped[b] else now)
                if out != after[b]:
                    after[b] = out
                    changed = True
    return before, after


def read_back(function, on):
    """Find updates that combine a field with a number read through another pointer and store the result in that
    field (field += *step). This rule applies to files without SSE arithmetic.
    Later uses read the rounded field from memory. The first later use in the same block can still read the value
    on the float unit if no store or call that clears the unit intervenes.
    Return {name: (the line of the store, the line of that use or None)}."""
    f, found = function, {}

    def loads(i):
        """the addresses that the expression of line i reads floats from"""
        for x in f.operands(i):
            d = f.defined.get(x)
            m = LOADED_PLACE.match(f.lines[d]) if d is not None else None
            if m:
                yield m.group(1)
            elif d in f.steps and f.of_the_source(d) and f.block[d] == f.block[i]:
                yield from loads(d)

    for s, line in enumerate(f.lines):
        m = STORE.match(line)
        i = f.defined.get(m.group(1)) if m else None
        if i not in on or f.steps[i][0] != "binary" or f.block[i] != f.block[s]:
            continue
        read = list(loads(i))
        if m.group(2) not in read or all(f.base_pointer(p) == f.base_pointer(m.group(2)) for p in read):
            continue
        behind = [u for u in f.uses[m.group(1)] if u > s and f.block[u] == f.block[s]]
        near = behind and not any(f.stores[k] or f.lines[k].startswith("  store ") for k in range(s + 1, behind[0]))
        found[m.group(1)] = (s, behind[0] if near else None)
    return found
