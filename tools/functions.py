"""Discover function boundaries, calls and jump tables in XBE code.

Start with discover() near the bottom. inventory.py calls it for each code
section. disasm.py uses CodeSlice, is_switch_jump() and switch_tables()
to list switch tables. d3d_call_audit.py uses body_calls() for direct calls.
Run python tools/functions.py FILE to count functions, bytes and jump tables
in the XBE's .text section.
"""
import argparse
import bisect
import struct
from dataclasses import dataclass, field

from capstone import CS_ARCH_X86, CS_MODE_32, Cs
from capstone import x86

from xbe import Section, load

MAX_TABLE = 512    # maximum entries to examine in one switch table
MAX_BODY = 0x4000  # maximum distance in bytes from the function start to a local jump target


@dataclass
class Function:
    """A traced function occupies [start, end), including its jump tables.
    calls and tail_jumps hold target addresses. Each table is a tuple of
    (start address, entry width in bytes, entry count)."""

    start: int
    end: int
    calls: set = field(default_factory=set)
    tail_jumps: set = field(default_factory=set)
    tables: list = field(default_factory=list)
    sites: list = field(default_factory=list, repr=False, compare=False)  # (site va, target, 'call'|'tail')
    code: dict = field(default_factory=dict, repr=False, compare=False)  # instruction va -> size, as traced
    # whether some path may leave other than by a tail jump: a ret, an indirect
    # jump, or a path the trace could not follow (counted as one, to be safe)
    exits: bool = field(default=False, repr=False, compare=False)


def is_filler(ins):
    """Alignment filler: nop, int3, mov r, r, or lea r, [r + 0]."""
    if ins.mnemonic in ('nop', 'int3'):
        return True
    if len(ins.operands) != 2:
        return False
    a, b = ins.operands
    if ins.mnemonic == 'mov':
        return a.type == b.type == x86.X86_OP_REG and a.reg == b.reg
    if ins.mnemonic == 'lea':
        return (a.type == x86.X86_OP_REG and b.type == x86.X86_OP_MEM and b.mem.base == a.reg
                and b.mem.index == 0 and b.mem.disp == 0)
    return False


class CodeSlice:
    """Read and decode a function or section by virtual address."""

    def __init__(self, data, va):
        self.bytes = data
        self.lo = va
        self.hi = va + len(data)
        self.md = Cs(CS_ARCH_X86, CS_MODE_32)
        self.md.detail = True
        self.never = set()  # functions found never to return (see _never_return)

    def inside(self, va):
        return self.lo <= va < self.hi

    def at(self, va):
        """Decode one instruction at va, or return None if decoding fails.
        A 16-byte window holds even the longest x86 instruction (15 bytes)."""
        o = va - self.lo
        return next(self.md.disasm(self.bytes[o:o + 16], va), None)

    def dword(self, va):
        o = va - self.lo
        return struct.unpack_from('<I', self.bytes, o)[0] if 0 <= o <= len(self.bytes) - 4 else None

    def byte(self, va):
        o = va - self.lo
        return self.bytes[o] if 0 <= o < len(self.bytes) else None

    def boundary(self, va):
        """Recognize a possible start at the section beginning, a 16-byte
        boundary, or just after int3 (CC), ret (C3) or ret imm16 (C2 plus
        two bytes). These byte patterns can also occur inside instructions."""
        if va == self.lo or va % 16 == 0:
            return True
        o = va - self.lo
        before = self.bytes[max(0, o - 3):o]
        return before[-1:] in (b'\xcc', b'\xc3') or (len(before) == 3 and before[0] == 0xC2)

    def prologue(self, va):
        """Whether va starts a frame: push ebp ; mov ebp, esp."""
        o = va - self.lo
        return self.bytes[o:o + 3] == b'\x55\x8b\xec'


def _bound_check(code, block):
    """Return (entry count, byte index table displacement) for a switch.
    Either value can be None.

    Scan backwards for a byte load by movzx and the nearest cmp with an
    immediate. Treat the immediate as the largest allowed index only if
    the first following jump, setcc or cmovcc is ja."""
    bound, index = 0, None
    for k in range(len(block) - 1, -1, -1):
        ins = block[k]
        if (index is None and ins.mnemonic == 'movzx' and ins.operands[1].type == x86.X86_OP_MEM
                and ins.operands[1].size == 1 and code.inside(ins.operands[1].mem.disp)):
            index = ins.operands[1].mem.disp
        if ins.mnemonic == 'cmp' and ins.operands[1].type == x86.X86_OP_IMM:
            reader = next((i for i in block[k + 1:] if i.mnemonic.startswith(('j', 'set', 'cmov'))), None)
            if reader is not None and reader.mnemonic == 'ja':
                bound = ins.operands[1].imm + 1
            break
    # Retail-specific: a cmp against -1 gives a bound of 0.
    return (bound if 0 < bound <= MAX_TABLE else None), index


def _entries(code, table, valid):
    """Count up to MAX_TABLE consecutive four-byte case addresses at table.
    Stop at an invalid address or a pointer into the table read so far.
    Retail switches without a bound check can have null entries for unused
    index values, so those entries count too."""
    n = 0
    while n < MAX_TABLE:
        t = code.dword(table + 4 * n)
        if t is None or (t != 0 and (not valid(t) or table <= t < table + 4 * (n + 1))):
            break
        n += 1
    return n


def _index_table(code, va, label_count, bound):
    """Return the length of a candidate byte index table at va, or None.
    Read bound bytes if known. Otherwise read while the indices fit the
    label table, up to MAX_TABLE entries. In either case the largest index
    must select the last label."""
    if bound:
        indices = [code.byte(va + k) for k in range(bound)]
        if None in indices:
            return None
    else:
        indices = []
        while len(indices) < MAX_TABLE and (b := code.byte(va + len(indices))) is not None and b < label_count:
            indices.append(b)
    return len(indices) if indices and max(indices) == label_count - 1 else None


def switch_tables(code, block, jump, valid):
    """Find the tables used by the `jmp [r*4 + table]` at the end of block.
    Return a list of (address, entry width in bytes, entry count), or [] if
    no table fits. A two-level switch has a table of four-byte case addresses
    followed by a table of one-byte indices into it. valid(t) tests whether
    address t can be a case label in this function.

    MSVC 7.1 places a switch's tables after the function's code: the label
    table, then a two-level switch's byte index table right after it. A
    switch over every value of its index (no default) has no bound check,
    and the code may fold the lowest case value into the displacements, so
    the tables' extents come from their contents."""
    table = jump.operands[0].mem.disp
    bound, index = _bound_check(code, block)
    labels = _entries(code, table, valid)
    if index is not None:
        # Try the longest label table first. If no split fits the bound,
        # try again using the contents to find the end of the index table.
        # The displacement can precede the table by the lowest case value.
        for index_bound in (bound, None):
            for label_count in range(labels, 0, -1):
                index_count = _index_table(code, table + 4 * label_count, label_count, index_bound)
                if index_count and index < table + 4 * label_count + index_count:
                    return [(table, 4, label_count), (table + 4 * label_count, 1, index_count)]
    elif bound and labels >= bound:
        return [(table, 4, bound)]
    # Fall back to the label scan. An all-null table gives no evidence of a switch.
    if any(code.dword(table + 4 * k) for k in range(labels)):
        return [(table, 4, labels)]
    return []


def _trace(code, start, starts):
    """Trace reachable instructions from start and return a Function.
    A direct unconditional jump to another address in starts is a tail call.
    A preceding int3 gives a tentative tail call that the trace can reconsider."""
    fn = Function(start, start)
    seen, work = fn.code, [start]
    padded = set()  # tail-jump targets taken for functions only for the int3 before them

    def near(va):
        return code.inside(va) and 0 <= va - start <= MAX_BODY

    def tail(target):
        """Identify a direct tail call to another function in starts or this section.

        Return 'padded' if only a preceding int3 (0xCC) suggests a tail
        call. An unknown target outside the section returns False so
        _follow_jump records an untraceable exit.
        """
        if target == start:
            return False
        if target in starts:
            return True
        if not code.inside(target):
            return False
        if target < start or target - start > MAX_BODY or code.prologue(target):
            return True
        return 'padded' if code.byte(target - 1) == 0xCC else False

    def own_byte(va):
        """Whether this trace decoded va as part of an instruction other than int3."""
        return (any(seen.get(a, 0) > va - a for a in range(va - 15, va + 1))
                and not (seen.get(va) == 1 and code.byte(va) == 0xCC))
    while work:
        _descend(code, fn, seen, work, near, tail, padded)
        # 0xCC also occurs inside instructions ([ebp - 0x34]): a target whose
        # 0xCC this trace decoded as part of an instruction is the function's own
        for target in [t for t in padded if own_byte(t - 1)]:
            fn.tail_jumps.discard(target)
            fn.sites[:] = [s for s in fn.sites if not (s[1] == target and s[2] == 'tail')]
            padded.discard(target)
            work.append(target)
    _merge_tables(fn)
    return fn


def body_calls(data, va):
    """Trace one function whose data begins at va. Return a set of
    (offset in data, absolute target address) for reachable five-byte
    calls encoded as E8 followed by a four-byte relative displacement."""
    fn = _trace(CodeSlice(data, va), va, set())
    return {(site - va, target) for site, target, kind in fn.sites
            if kind == 'call' and fn.code[site] == 5 and data[site - va] == 0xe8}


def is_switch_jump(code, op):
    """Does this jump use the addressing mode of a possible switch table in this section?"""
    return (op.type == x86.X86_OP_MEM and op.mem.base == 0 and op.mem.index != 0
            and op.mem.scale == 4 and code.inside(op.mem.disp))


def _follow_jump(code, fn, work, near, tail, padded, block):
    """Classify the jmp ending block. Queue local targets in work and record
    tail calls, switch tables or an untraceable exit in fn. near tests case
    labels and tail identifies direct tail calls in starts or this section."""
    ins = block[-1]
    va, op = ins.address, ins.operands[0]
    if op.type == x86.X86_OP_IMM:
        # Padding and frame prologues identify otherwise unknown tail calls.
        leaves = tail(op.imm)
        if leaves:
            fn.tail_jumps.add(op.imm)
            fn.sites.append((va, op.imm, 'tail'))
            if leaves == 'padded':
                padded.add(op.imm)
        elif code.inside(op.imm):
            work.append(op.imm)
        else:
            fn.exits = True
    elif is_switch_jump(code, op) and (tables := switch_tables(code, block, ins, near)):
        # a switch: its labels are this function's code and its
        # tables this function's data (an entry outside the
        # function is not one of its labels)
        for table, width, count in tables:
            fn.tables.append((table, width, count))
            fn.end = max(fn.end, table + width * count)
            if width == 4:
                work.extend(t for k in range(count) if (t := code.dword(table + 4 * k)))
    else:
        fn.exits = True  # an indirect jump


def _descend(code, fn, seen, work, near, tail, padded):
    """Trace each address in work until the path ends or reaches seen code.
    Record instruction sizes in seen and queue further branch targets.
    Keep the fall-through path in block so a switch can find its bound check."""
    while work:
        va = work.pop()
        block = []
        while code.inside(va) and va not in seen:
            ins = code.at(va)
            if ins is None:
                fn.exits = True  # a path the trace cannot follow
                break
            seen[va] = ins.size
            block.append(ins)
            fn.end = max(fn.end, va + ins.size)
            mnemonic = ins.mnemonic
            op = ins.operands[0] if ins.operands else None
            if mnemonic == 'call' and op.type == x86.X86_OP_IMM:
                fn.calls.add(op.imm)
                fn.sites.append((va, op.imm, 'call'))
                if op.imm in code.never:
                    _restores(code, va + ins.size, seen, fn)
                    break
            elif mnemonic == 'jmp':
                _follow_jump(code, fn, work, near, tail, padded, block)
                break
            elif mnemonic.startswith('j') or mnemonic.startswith('loop'):
                if op.type == x86.X86_OP_IMM and near(op.imm):
                    work.append(op.imm)
                else:
                    fn.exits = True
            elif mnemonic in ('ret', 'int3', 'hlt'):
                fn.exits = True  # int3 and hlt too, to be safe
                break
            va += ins.size
        else:
            fn.exits |= not code.inside(va)


def _restores(code, va, seen, fn):
    """Include consecutive register pops at va in fn after a call that never
    returns. The compiler can still emit register restores there. At retail
    0x2305ef the call to 0x2238f4 is followed by pop esi, then another function."""
    while (code.inside(va) and va not in seen and (ins := code.at(va)) is not None
           and ins.mnemonic == 'pop' and ins.operands[0].type == x86.X86_OP_REG):
        seen[va] = ins.size
        fn.end = max(fn.end, va + ins.size)
        va += ins.size


def _merge_tables(fn):
    """Remove duplicate tables and trim each label table at the next one's
    start. A scan without a bound can mistake two adjacent tables for one."""
    label_tables = sorted({t for t, width, _ in fn.tables if width == 4})
    tables = set()
    for table, width, count in fn.tables:
        if width == 4 and (i := bisect.bisect_right(label_tables, table)) < len(label_tables):
            count = min(count, max(1, (label_tables[i] - table) // 4))
        tables.add((table, width, count))
    fn.tables = sorted(tables)


def _pointer_starts(image, section, code):
    """Return possible function starts referenced by four-byte words in
    every section except the one being traced."""
    found = set()
    for s in image.sections:
        if s is section:
            continue
        data = image.section_bytes(s)
        for o in range(0, len(data) - 3, 4):
            v = struct.unpack_from('<I', data, o)[0]
            if code.inside(v) and code.boundary(v):
                found.add(v)
    return found


def _sweep_starts(code):
    """Scan the section once. Return direct call targets, 16-byte-aligned
    code addresses in push/mov immediates, and a map from push sites to
    the code addresses they push. The map also includes unaligned addresses."""
    calls, immediates, pushes = set(), set(), {}
    lite = Cs(CS_ARCH_X86, CS_MODE_32)
    lite.skipdata = True
    for va, _, mnemonic, op_str in lite.disasm_lite(code.bytes, code.lo):
        if mnemonic == 'call' and op_str.startswith('0x'):
            v = int(op_str, 16)
            if code.inside(v):
                calls.add(v)
        elif mnemonic in ('push', 'mov') and op_str.split(', ')[-1].startswith('0x'):
            v = int(op_str.split(', ')[-1], 16)
            if code.inside(v) and v % 16 == 0:
                immediates.add(v)
            if mnemonic == 'push' and code.inside(v):
                pushes[va] = v
    return calls, immediates, pushes


MAX_ARGUMENT_WALK = 24  # instructions from a push to the call that takes it


def _argument_slot(code, site):
    """Estimate which stack argument the push at site supplies.
    Return (callee, zero-based argument position), counting later pushes
    before the direct call. Follow direct jumps and take the fall-through
    path at conditional branches. Return None if the walk loses track of
    the stack or reaches its instruction limit without finding the call."""
    va, position = site + code.at(site).size, 0
    for _ in range(MAX_ARGUMENT_WALK):
        ins = code.at(va) if code.inside(va) else None
        if ins is None:
            return None
        mnemonic = ins.mnemonic
        op = ins.operands[0] if ins.operands else None
        if mnemonic == 'push':
            position += 1
        elif mnemonic == 'call':
            return (op.imm, position) if op.type == x86.X86_OP_IMM else None
        elif mnemonic == 'jmp':
            if op.type != x86.X86_OP_IMM:
                return None
            va = op.imm
            continue
        elif (mnemonic in ('pop', 'ret', 'leave', 'int3', 'hlt') or mnemonic.startswith(('push', 'pop'))
              or (ins.operands and op.type == x86.X86_OP_REG and op.reg == x86.X86_REG_ESP)):
            return None
        va += ins.size
    return None


def _argument_starts(code, pushes, slots, functions):
    """Find possible callbacks by grouping pushes by callee and argument position.
    If a group contains a known function start, return its other addresses
    where a trace decoded an instruction. slots caches _argument_slot by push site."""
    by_slot = {}
    for site, v in pushes.items():
        if site not in slots:
            slots[site] = _argument_slot(code, site)
        if slots[site] is not None:
            by_slot.setdefault(slots[site], set()).add(v)
    decoded = _decoded(functions, {v for vs in by_slot.values() for v in vs} - functions.keys())
    return {v for vs in by_slot.values() if vs & functions.keys() for v in vs & decoded}


def _covering(functions, va):
    """Find earlier traces that cover va in functions sorted by start.
    Limit the backward search to four times MAX_BODY (64 KiB)."""
    starts = list(functions)
    i = bisect.bisect_left(starts, va)
    out = []
    while i > 0 and starts[i - 1] > va - 4 * MAX_BODY:
        i -= 1
        if functions[starts[i]].end > va:
            out.append(functions[starts[i]])
    return out


def _decoded(functions, addresses):
    """The addresses where some trace decoded an instruction."""
    ordered = dict(sorted(functions.items()))
    return {a for a in addresses if any(a in f.code for f in _covering(ordered, a))}


def _straddled(functions, addresses):
    """The addresses that lie inside an instruction another trace decoded."""
    ordered = dict(sorted(functions.items()))
    return {a for a in addresses
            if any(f.code.get(b, 0) > a - b
                   for f in _covering(ordered, a)
                   for b in range(a - 15, a))}  # x86 instructions occupy at most 15 bytes


def _spans(functions):
    return sorted((f.start, f.end) for f in functions.values())


def _first_code(code, va, memo):
    """The first address at or after va that holds an instruction other than
    filler (stepping over undecodable bytes), or None before the section's end.
    memo caches the answer for every address stepped through."""
    path = []
    while va not in memo and va < code.hi:
        path.append(va)
        ins = code.at(va)
        if ins is None:
            va += 1
        elif is_filler(ins):
            va += ins.size
        else:
            memo[va] = va
            break
    result = memo.get(va)
    for p in path:
        memo[p] = result
    return result


def _gaps(code, functions, memo):
    """Starts of code that no function covers, after skipping filler. memo is
    shared between passes (see _first_code)."""
    found, cursor = set(), code.lo
    for start, end in _spans(functions) + [(code.hi, code.hi)]:
        first = _first_code(code, cursor, memo) if cursor < start else None
        if first is not None and first < start:
            found.add(first)
        cursor = max(cursor, end)
    return found


def _clamp(functions):
    """Cut overlapping traces at the next function's start, in address order.
    A trace can run into another function if it misses a tail call or follows
    a call that never returns. Drop calls and tail jumps at or beyond the cut,
    and tables that start there or later. Keep the original sites and code."""
    starts = list(functions)
    for fn, nxt in zip(functions.values(), starts[1:]):
        if fn.end > nxt:
            fn.end = nxt
            fn.calls = {t for site, t, kind in fn.sites if kind == 'call' and site < nxt}
            fn.tail_jumps = {t for site, t, kind in fn.sites if kind == 'tail' and site < nxt}
            fn.tables = [t for t in fn.tables if t[0] < nxt]


def _trace_all(code, queue, starts, functions, rejected=frozenset()):
    """Traces the queued starts, and then the tail-jump targets they turn up
    (none of the rejected ones). Returns the functions traced."""
    traced = []
    while queue:
        starts |= queue
        for start in sorted(queue):
            functions[start] = _trace(code, start, starts)
            traced.append(functions[start])
        queue = {t for f in traced for t in f.tail_jumps if code.inside(t)} - functions.keys() - rejected
    return traced


def _never_return(code, functions, starts):
    """Find functions with no exit except tail calls to known non-returning
    functions. An endless loop qualifies too, as at retail 0x2238f4.

    Add their starts to code.never and retrace callers so each affected path
    stops after the call and any register restores. Repeat until no more
    functions qualify. Return whether any caller was retraced."""
    retraced = False
    while new := {s for s, f in functions.items() if not f.exits and f.tail_jumps <= code.never} - code.never:
        code.never |= new
        for start in [s for s, f in functions.items() if f.calls & new]:
            functions[start] = _trace(code, start, starts)
            retraced = True
    return retraced


def _inside_any(functions, addresses):
    """The addresses that lie strictly inside some function's traced extent."""
    spans = _spans(functions)
    firsts = [s for s, _ in spans]
    # Traces can overlap. reach[i] is the furthest end among spans 0 through i.
    reach, farthest = [], 0
    for _, end in spans:
        farthest = max(farthest, end)
        reach.append(farthest)
    return {a for a in addresses
            if (i := bisect.bisect_left(firsts, a)) and reach[i - 1] > a}


def _real(code, starts):
    """The starts that hold an instruction other than filler."""
    return {s for s in starts if (ins := code.at(s)) is not None and not is_filler(ins)}


def _trace_guesses(code, weak, pushes, starts, functions, rejected):
    """Extend starts and functions with guesses from pointers, gaps and
    callback arguments. Remove guesses that split instructions and record
    them in rejected. Return the gap search cache for use after clamping."""
    weak = sorted(weak - functions.keys())
    inside_strong = _inside_any(functions, weak)
    live, groups = [], {}  # guessed start -> the starts its tracing turned up

    def guess(start):
        traced = _trace_all(code, {start}, starts, functions, rejected)
        groups[start] = [f.start for f in traced]
        return traced
    for w in weak:
        # drop weak starts inside any function accepted so far, strong or weak
        live = [f for f in live if f.end > w]
        if w in inside_strong or w in functions or any(f.start < w for f in live):
            continue
        live += guess(w)
    gap_memo = {}

    def fill_gaps():
        while pending := _gaps(code, functions, gap_memo) - functions.keys() - rejected:
            for start in sorted(pending):
                guess(start)
    fill_gaps()
    slots = {}
    while True:
        # code after a call that never returns is another function's (retail
        # 0x2305f5 after 0x2305ef: call 0x2238f4 ; pop esi)
        while _never_return(code, functions, starts):
            fill_gaps()
        # A data pointer can land inside an instruction (retail 0x232400).
        # Remove that guess and the starts found by tracing it. The next
        # gap search can recover any real functions in the uncovered bytes.
        bogus = _straddled(functions, groups.keys() & functions.keys())
        rejected |= bogus
        for w in bogus:
            for s in groups.pop(w):
                functions.pop(s, None)
                starts.discard(s)
        # a function only ever reached through a pointer passed as an argument,
        # with no alignment or padding to show (retail 0x236973, 0x236989)
        found = _argument_starts(code, pushes, slots, functions) - functions.keys() - rejected
        if not bogus and not found:
            break
        for start in sorted(found):
            guess(start)
        fill_gaps()
    return gap_memo


def discover(image, seeds=(), section='.text', not_starts=frozenset()):
    """Return {start: Function} for one code section, selected by name or Section.
    seeds supplies known starts. not_starts excludes addresses from the initial
    traces and guesses. The final gap search does not consult that exclusion."""
    if not isinstance(section, Section):
        section = image.section(section)
    code = CodeSlice(image.section_bytes(section), section.va)
    # Trace the entry, seeds and direct call targets first (strong starts).
    # Pointers from other sections and push/mov immediates give weak starts.
    # Ignore a weak start already covered by an accepted trace.
    calls, immediates, pushes = _sweep_starts(code)
    rejected = set(not_starts)  # _trace_guesses adds guesses that split instructions
    # Filter filler from call targets and pointer candidates. Trust the entry and seeds.
    strong = ({s for s in {image.entry} | set(seeds) if code.inside(s)} | _real(code, calls)) - rejected
    weak = _real(code, immediates | _pointer_starts(image, section, code)) - rejected
    starts, functions = set(), {}
    _trace_all(code, set(strong), starts, functions, rejected)
    gap_memo = _trace_guesses(code, weak, pushes, starts, functions, rejected)
    functions = dict(sorted(functions.items()))
    _clamp(functions)
    # Clamping can uncover a jump target beyond the next function.
    # Search the gaps again to recover such functions. At retail 0x2382d6,
    # press_key jumps to toggle_accents at 0x238acf.
    while pending := _gaps(code, functions, gap_memo) - functions.keys():
        _trace_all(code, pending, starts, functions)
        functions = dict(sorted(functions.items()))
        _clamp(functions)
    return {s: f for s, f in functions.items() if f.end > f.start}


def main():
    ap = argparse.ArgumentParser(description="Count functions, bytes and jump tables in an XBE's .text section.")
    ap.add_argument('xbe', help='path to the Xbox executable')
    args = ap.parse_args()
    found = discover(load(args.xbe))
    total = sum(f.end - f.start for f in found.values())
    tables = sum(len(f.tables) for f in found.values())
    print(f'{len(found)} functions, {total} bytes, {tables} jump tables')


if __name__ == '__main__':
    main()
