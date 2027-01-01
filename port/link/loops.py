#!/usr/bin/env python3
"""port/link/loops.py finds paths through 32-bit x86 loops that can repeat
forever under the model below. The walk estimates the effects of some
instructions, so its findings need review.

The game waits for another thread by reading a flag without telling the
compiler that the flag can change. It also ends three functions with an
endless loop on purpose. An optimizing compiler may read a flag just once,
or drop an endless loop and let execution run into the next function.

This file looks for two kinds of repeating path in the compiled code.

  wait     A test on the repeating path depends on a read outside the
           stack that the walk could not supply from a previous store.
  endless  No test on the repeating path depends on such a read. This
           includes waits whose flag the compiler reads only once,
           before the loop.

The result for a loop is endless if the walk finds any endless path
from any entry. Otherwise it is wait if the walk finds a waiting path.

The walk starts at each entry to a loop. Each register and memory word
starts with a distinct unknown value, except for registers known to hold
constants. A store changes only the address it names. The walk tries both
outcomes of an unknown test and remembers the choice on each path.

A path can repeat forever if it reaches the same instruction with the same
registers, memory and flags. A counter or a pointer advancing through a
list keeps changing, so the walk stops at a depth or step limit.

The walk skips loops longer than MAX_LOOP instructions, ignoring mnemonics that start with nop.
It stops at calls and indirect jumps.

Start at scan for a set of objects. object_loops reads objdump's listing
and needs no list of functions to check. function_loops finds the loops
and their entries. Walk.run follows the paths from one entry.

port/link.py requests loops.tsv with --loops or, unless --no-loops is set,
with --game-opt. --compare compares available lists. To run this file alone:

    python3 port/link/loops.py [--jobs N] [--list FILE] [--kept FILE] [OBJECT-OR-FOLDER ...]

Give objects or folders on the command line, a list of objects with --list, or both.

--kept FILE caches the rows by the object's contents. An unchanged object
is still read to compute its hash, but need not be disassembled again.
A change to this script invalidates the cache. For the disassembler, the
check uses its resolved path and, when available, its size and modification time.
port/link.py uses --kept and clears the cache first unless given --reuse.
"""
import argparse
import concurrent.futures
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

MAX_DEPTH = 6           # an unknown built from more steps than this is taken to grow
MAX_STEPS = 1500        # instructions followed for one entry of one loop
MAX_LOOP = 40           # a longer loop is left out (mnemonics starting with nop do not count)
MAX_LISTING_INSTRUCTIONS = 16
INSN_RE = re.compile(r"^\s*([0-9a-f]+):\t(\S+)\s*(.*)$")
FUNC_RE = re.compile(r"^[0-9a-f]+ <(.*)>:$")
MEM_RE = re.compile(r"^(?:%(\w\w):)?(-?(?:0x)?[0-9a-f]+)?(?:\((%\w+)?(?:,(%\w+)(?:,(\d))?)?\))?$")
PREFIXES = ("lock", "rep", "repz", "repnz", "repe", "repne", "data16", "cs", "ds", "es", "ss", "fs", "gs", "notrack")
REG32 = {}
for _r in "abcd":
    for _n, _part in (("e%sx" % _r, "full"), ("%sx" % _r, "word"), ("%sl" % _r, "low"), ("%sh" % _r, "high")):
        REG32[_n] = ("e%sx" % _r, _part)
for _r in ("si", "di", "bp", "sp"):
    REG32["e" + _r], REG32[_r] = ("e" + _r, "full"), ("e" + _r, "word")
FULL_REGISTER_COUNT = len({full for full, _ in REG32.values()})
# each condition as (test, sense): je and jne are one test
CONDITIONS = {"e": ("e", True), "z": ("e", True), "ne": ("e", False), "nz": ("e", False),
              "l": ("l", True), "nge": ("l", True), "ge": ("l", False), "nl": ("l", False),
              "le": ("le", True), "ng": ("le", True), "g": ("le", False), "nle": ("le", False),
              "b": ("b", True), "c": ("b", True), "nae": ("b", True), "ae": ("b", False), "nb": ("b", False),
              "nc": ("b", False), "be": ("be", True), "na": ("be", True), "a": ("be", False), "nbe": ("be", False),
              "s": ("s", True), "ns": ("s", False), "p": ("p", True), "np": ("p", False),
              "o": ("o", True), "no": ("o", False)}
PART_MASK = {"low": 0xff, "high": 0xff, "word": 0xffff, "full": 0xffffffff}


class GiveUp(Exception):
    """The walk met a value that grows or an instruction it cannot follow."""


# The walk represents values as tuples so it can compare states.
# A write to part of a register gives ("op", depth, "part", part, value, before).
# For "low" and "word", two known numbers give a number instead.
# part is "low", "high" or "word". before is the whole register that the write changes.
# A write to the same part as the most recent write replaces that write.
NUMBER = "n"      # ("n", number) is a known number.
INPUT = "in"      # ("in", name) is an unknown input, such as a register at entry.
OPERATION = "op"  # ("op", depth, operation, ...) is a result built from other values.
ADDRESS = "at"    # ("at", depth, segment, displacement, terms) is a memory address.
# Each term is a pair of a register value and its scale.


def number(v):
    return v[1] if v[0] == NUMBER else None


def expression_depth(inputs):
    """Count one step beyond the deepest input operation and stop the walk if it grows too deep."""
    depth = 1 + max((v[1] for v in inputs if isinstance(v, tuple) and v[0] == OPERATION), default=0)
    if depth > MAX_DEPTH:
        raise GiveUp()
    return depth


def make(operation, *inputs):
    """Build a result from an operation and its inputs."""
    return (OPERATION, expression_depth(inputs), operation) + inputs


def writes_part(value, part):
    """Return whether the value is an expression for a write to exactly the requested part."""
    return value[0] == OPERATION and value[2] == "part" and value[3] == part


def split_operands(text):
    out, depth, cur = [], 0, ""
    for c in text:
        if c == "," and depth == 0:
            out.append(cur.strip())
            cur = ""
            continue
        depth += (c == "(") - (c == ")")
        cur += c
    if cur.strip():
        out.append(cur.strip())
    return out


class State:
    """The registers, the memory words written so far, the flags, and
    which way each unknown test went.
    flags is ("cmp" or "test", first operand, second operand, operand mask)
    where outcome may decide a test. Any other first item leaves it unknown.
    went maps (flags, test) to the truth value chosen on this path."""
    __slots__ = ("regs", "mem", "flags", "went")

    def __init__(self, other=None):
        self.regs = dict(other.regs) if other else {}
        self.mem = dict(other.mem) if other else {}
        self.flags = other.flags if other else ("flags", "at entry")
        self.went = dict(other.went) if other else {}

    def key(self):
        return (frozenset(self.regs.items()), frozenset(self.mem.items()), self.flags)

    def reg(self, name):
        full, part = REG32.get(name, (name, "full"))
        v = self.regs.get(full, (INPUT, full))
        if part == "full":
            return v
        if writes_part(v, part):
            return v[4]
        if v[0] == NUMBER:
            return (NUMBER, (v[1] >> 8 if part == "high" else v[1]) & PART_MASK[part])
        return make("read", part, v)

    def set_reg(self, name, value):
        full, part = REG32.get(name, (name, "full"))
        if part != "full":
            old = self.regs.get(full, (INPUT, full))
            if old[0] == NUMBER and value[0] == NUMBER and part != "high":
                value = (NUMBER, (old[1] & ~PART_MASK[part] & 0xffffffff) | (value[1] & PART_MASK[part]))
            else:
                if writes_part(old, part):
                    old = old[5]
                value = make("part", part, value, old)
        if value == (INPUT, full):
            self.regs.pop(full, None)
        else:
            self.regs[full] = value


def address(state, text):
    """Return the address of a memory operand using the current register values.
    Return None for empty text or an operand that does not match MEM_RE."""
    m = MEM_RE.match(text)
    if not m or not text:
        return None
    seg, disp, base, index, scale = m.groups()
    terms, total = [], int(disp, 16) if disp else 0
    for reg, k in ((base, 1), (index, int(scale or 1))):
        if reg:
            v = state.reg(reg[1:])
            if number(v) is not None:
                total += k * number(v)
            else:
                terms.append((v, k))
    total &= 0xffffffff
    depth = expression_depth(v for v, _ in terms)
    return (ADDRESS, depth, seg or "", total, tuple(terms))


def operation_at(operation, place):
    """Build the value that a load or lea gives for this address.
    It keeps the address's depth, so both together count as one step."""
    return (OPERATION, place[1], operation, place[2:])


def on_stack(place):
    return any(v in ((INPUT, "ebp"), (INPUT, "esp")) for v, k in place[4])


def read(state, text, reads=None, mask=0xffffffff):
    """An operand's value; a read of unwritten memory outside the stack goes to reads."""
    if text.startswith("$"):
        try:
            return (NUMBER, int(text[1:], 16) & mask)
        except ValueError:
            return (INPUT, text)
    if text.startswith("%") and ":" not in text:
        return state.reg(text[1:])
    place = address(state, text)
    if place is None:
        return (INPUT, text)
    if place in state.mem:
        return state.mem[place]
    value = operation_at("load", place)
    if reads is not None and not on_stack(place):
        reads.add(value)
    return value


def write(state, text, value):
    if text.startswith("%") and ":" not in text:
        state.set_reg(text[1:], value)
        return
    place = address(state, text)
    if place is not None:
        state.mem[place] = value


def signed(v, mask):
    return v - mask - 1 if v > mask >> 1 else v


def outcome(flags, test):
    """What a condition on two known numbers gives, or None."""
    if flags[0] not in ("cmp", "test") or number(flags[1]) is None or number(flags[2]) is None:
        return None
    mask = flags[3]
    b, a = number(flags[1]) & mask, number(flags[2]) & mask        # AT&T order: cmp b,a compares a with b
    if flags[0] == "test":
        a, b = a & b, 0
    return {"e": a == b, "l": signed(a, mask) < signed(b, mask), "le": signed(a, mask) <= signed(b, mask),
            "b": a < b, "be": a <= b, "s": bool((a - b) & (mask + 1) >> 1)}.get(test)


def operand_mask(mnemonic, operands):
    """Return the mask for the size of an instruction's operands.
    The first operand that is a register gives the size. Without one, a b or w at the
    end of a cmp, test or mov does. Anything else counts as 4 bytes."""
    for o in operands:
        if o.startswith("%") and o[1:] in REG32:
            return PART_MASK[REG32[o[1:]][1]]
    return {"b": 0xff, "w": 0xffff}.get(mnemonic[-1:], 0xffffffff) if mnemonic[:3] in ("cmp", "tes", "mov") \
        else 0xffffffff


def condition(mnemonic, stem):
    c = mnemonic[len(stem):]
    return CONDITIONS.get(c)


ARITHMETIC = {"add": lambda x, y: x + y, "inc": lambda x, y: x + y, "sub": lambda x, y: x - y, "dec": lambda x, y: x - y,
              "and": lambda x, y: x & y, "or": lambda x, y: x | y, "xor": lambda x, y: x ^ y}
NOTHING_DONE = ("nop", "pause", "endbr", "fwait", "lfence", "mfence", "sfence")


def step(state, m, ops, reads):
    """Carries out one instruction that is no jump. A conditional move or a
    condition taken as a value is the caller's (it may go both ways)."""
    two, mask = len(ops) == 2, operand_mask(m, ops)
    base = m[:-1] if m[-1:] in "bwl" and m[:-1] in ARITHMETIC else m
    if m.startswith(NOTHING_DONE) or (m in ("xchg", "lea") and two and ops[0].strip("()") == ops[1]):
        return
    if two and m.startswith(("cmp", "test")) and not m.startswith("cmpxchg"):
        state.flags = (("cmp" if m[0] == "c" else "test"),
                       read(state, ops[0], reads, mask), read(state, ops[1], reads, mask), mask)
    elif two and m.startswith(("ucomis", "comis")):
        state.flags = (m, read(state, ops[0], reads), read(state, ops[1], reads), 0)
    elif two and m.startswith("mov"):
        write(state, ops[1], moved(m, read(state, ops[0], reads, mask)))
    elif two and m.startswith("lea"):
        write(state, ops[1], address_value(address(state, ops[0])))
    elif two and m.startswith(("xor", "sub", "pxor")) and ops[0] == ops[1]:
        write(state, ops[1], (NUMBER, 0))
        state.flags = ("cmp", (NUMBER, 0), (NUMBER, 0), 0xffffffff)
    elif ops and base in ARITHMETIC:
        by = (NUMBER, 1) if len(ops) == 1 else read(state, ops[0], reads, mask)
        result = arithmetic(base, read(state, ops[-1], reads, mask), by, mask)
        write(state, ops[-1], result)
        state.flags = ("cmp", (NUMBER, 0), result, mask)
    else:
        step_unknown(state, m, ops, reads)


def moved(m, value):
    """What a move writes: movzbl, movswl and their like make a value of 1 or
    2 bytes a whole one."""
    if len(m) != 6 or m[:4] not in ("movz", "movs"):
        return value
    if number(value) is None:
        return make(m, value)
    low_mask = 0xff if m[4] == "b" else 0xffff
    low = number(value) & low_mask
    return (NUMBER, (signed(low, low_mask) if m[3] == "s" else low) & 0xffffffff)


def address_value(place):
    """The value that lea makes of a place."""
    if place is None:
        raise GiveUp()
    total, terms = place[3], place[4]
    if not terms:
        return (NUMBER, total)
    if total == 0 and len(terms) == 1 and terms[0][1] == 1:
        return terms[0][0]
    return operation_at("lea", place)


def arithmetic(name, a, b, mask):
    if number(a) is not None and number(b) is not None:
        return (NUMBER, ARITHMETIC[name](number(a), number(b)) & mask)
    if name in ("and", "or") and a[0] == OPERATION and a[2:4] == (name, b):
        return a                                        # the same bits set or kept again
    return make(name, b, a)


SIGN_EXTENSIONS = ("cltd", "cwtl", "cdq")


def multiplies_or_divides(m, ops):
    """Whether the walk treats this multiply or divide as writing both eax and edx."""
    return m.startswith(("mul", "div", "idiv")) or (m.startswith("imul") and len(ops) == 1)


def step_unknown(state, m, ops, reads):
    """Model instructions that step does not handle individually.
    Build an unknown result from the inputs. The register "other" tracks
    changes to implicit state such as the x87 stack."""
    other = state.regs.get("other", (INPUT, "other"))
    grown = make(m, *([read(state, o, reads) for o in ops] or [other]))
    if m.startswith("f") or not ops:                    # the x87 stack and instructions with no operands
        state.regs["other"] = make(m, grown, other)
    if multiplies_or_divides(m, ops) or m in SIGN_EXTENSIONS:
        held = make(m, grown, state.reg("eax"), state.reg("edx"))
        state.set_reg("eax", held)
        state.set_reg("edx", held)
    elif ops and not m.startswith("f"):
        write(state, ops[-1], grown)
        if m.startswith(("push", "pop")):
            state.regs["esp"] = make(m, state.reg("esp"))
    elif ops and m.startswith(("fst", "fist")) and not ops[-1].startswith("%"):
        write(state, ops[-1], grown)
    state.flags = (m, grown)


def mentions(value, wanted):
    """Whether a value is built from one of the wanted ones."""
    if value in wanted:
        return True
    return isinstance(value, tuple) and any(mentions(v, wanted) for v in value if isinstance(v, tuple))


def constants_before(code, loop):
    """Estimate {register: value} from the last recognized writes before the
    loop in listing order, excluding registers the loop appears to write."""
    written = set()
    for i in loop:
        written |= registers_written(code[i][1], code[i][2])
    held, done = {}, set(written)
    for a, m, ops in reversed(code[:loop[0]]):
        if m.startswith("call"):
            done |= {"eax", "ecx", "edx"}
        for full in registers_written(m, ops) - done:
            done.add(full)
            if len(ops) == 2 and ops[1][1:] == full:
                if m in ("mov", "movl") and ops[0].startswith("$"):
                    held[full] = (NUMBER, int(ops[0][1:], 16) & 0xffffffff)
                elif m in ("xor", "xorl", "sub") and ops[0] == ops[1]:
                    held[full] = (NUMBER, 0)
        if len(done) >= FULL_REGISTER_COUNT:
            break
    return held


def registers_written(m, ops):
    """Estimate which whole registers to rule out as constants before a loop.
    This can count an operand that the instruction only reads. It also
    misses some implicit writes, such as the change to esp on a push."""
    # For an instruction without operands, only the sign extensions rule out
    # constants here. The walk can still change its implicit state.
    if m.startswith(("cmp", "test", "j", "nop", "push")) or not ops:
        return {"eax", "edx"} if m in SIGN_EXTENSIONS else set()
    out = set()
    if ops[-1].startswith("%") and ops[-1][1:] in REG32:
        out.add(REG32[ops[-1][1:]][0])
    if multiplies_or_divides(m, ops):
        out |= {"eax", "edx"}
    if m.startswith("xchg") and ops[0][1:] in REG32:
        out.add(REG32[ops[0][1:]][0])
    return out


def combine_findings(first, second):
    """Prefer an endless path to a wait, and either to no finding."""
    if first == "endless" or second == "endless":
        return "endless"
    return first or second


class Walk:
    """One loop followed from one entry. found: "endless", "wait" or None;
    gave_up: whether the walk ran out of steps or gave up without finding a cycle. joins: the
    places that more than one other leads to."""

    def __init__(self, code, succ, joins, loop, entry):
        self.code, self.succ, self.joins, self.inside, self.entry = code, succ, joins, set(loop), entry
        self.found, self.gave_up = None, False
        start = State()
        start.regs.update(constants_before(code, loop))
        # Each pending path has a next instruction and a state.
        # Each path entry records an instruction and state key, followed
        # by the memory reads and tests up to the next entry.
        self.pending, self.seen = [(entry, start, ())], set()

    def run(self):
        steps = 0
        while self.pending:
            at, state, path = self.pending.pop()
            while at in self.inside:
                steps += 1
                if steps > MAX_STEPS:
                    self.gave_up = True
                    return self
                if len(self.succ[at]) != 1 or at == self.entry or at in self.joins:
                    path = self.arrive(at, state, path)
                    if path is None:
                        break
                try:
                    at = self.follow(at, state, path)
                except GiveUp:
                    self.gave_up = True
                    break
        self.gave_up = self.gave_up and self.found is None
        return self

    def arrive(self, at, state, path):
        """Append this instruction and state to the path, or return None to stop.
        A repeat on this path identifies a cycle. On another path we can
        skip the remaining work only if the earlier test choices also match."""
        key = (at, state.key())
        for i, (before, _, _) in enumerate(path):
            if before == key:
                reads = set().union(*[reads for _, reads, _ in path[i:]])
                waits = any(mentions(test, reads) for _, _, tests in path[i:] for test in tests)
                self.found = combine_findings(self.found, "wait" if waits else "endless")
                return None
        whole = (key, frozenset(state.went.items()))
        if whole in self.seen:
            return None
        self.seen.add(whole)
        return path + ((key, set(), []),)

    def follow(self, at, state, path):
        """Carries out the instruction at a place; the place after it."""
        _, m, ops = self.code[at]
        _, reads, tests = path[-1]
        after = self.succ[at]
        if m.startswith("j") and m != "jmp":
            return self.decide(state, condition(m, "j"), path, lambda state, yes: after[0] if yes else after[1])
        if m.startswith(("set", "cmov")):
            def taken(state, yes):
                take(state, m, ops, yes, reads)
                return at + 1
            self.decide(state, condition(m, "set" if m[0] == "s" else "cmov"), path, taken)
        elif m != "jmp":
            step(state, m, ops, reads)
        return after[0]

    def decide(self, state, cond, path, go):
        """Goes one way of a condition, and leaves the other for later where it may
        go both. go(state, whether the condition holds) gives the place after."""
        if cond is None:
            raise GiveUp()
        test, sense = cond
        ways, asked = choose(state, cond), (state.flags, test)
        path[-1][2].append(state.flags)
        if len(ways) == 2:
            other = State(state)
            other.went[asked] = ways[1]
            self.pending.append((go(other, ways[1] == sense), other, tuple((k, set(r), list(t)) for k, r, t in path)))
            state.went[asked] = ways[0]
        return go(state, ways[0] == sense)


def take(state, mnemonic, ops, yes, reads):
    """A set or a conditional move whose condition is decided."""
    if mnemonic.startswith("set"):
        write(state, ops[-1], (NUMBER, int(yes)))
    elif yes:
        write(state, ops[1], read(state, ops[0], reads))


def choose(state, cond):
    """Return the possible truth values of the underlying test.
    Use the flags or an earlier choice on this path when possible.
    The caller applies the condition's sense, so je and jne get the same list."""
    known = outcome(state.flags, cond[0])
    if known is None:
        known = state.went.get((state.flags, cond[0]))
    return [True, False] if known is None else [bool(known)]


def components(succ):
    """Return groups of instructions that can all reach one another.
    Each group is as large as possible. Include a single instruction
    only if it leads back to itself. Use Tarjan's algorithm with an
    explicit stack. Return the instruction indices in each group in
    listing order."""
    n = len(succ)
    num, low, held, stack, out, count = [0] * n, [0] * n, [False] * n, [], [], 0
    for root in range(n):
        if num[root]:
            continue
        work = [(root, 0)]
        while work:
            v, k = work.pop()
            if k == 0:
                count += 1
                num[v] = low[v] = count
                stack.append(v)
                held[v] = True
            if k < len(succ[v]):
                work.append((v, k + 1))
                w = succ[v][k]
                if not num[w]:
                    work.append((w, 0))
                elif held[w]:
                    low[v] = min(low[v], num[w])
                continue
            if work:
                low[work[-1][0]] = min(low[work[-1][0]], low[v])
            if low[v] == num[v]:
                part = []
                while True:
                    w = stack.pop()
                    held[w] = False
                    part.append(w)
                    if w == v:
                        break
                if len(part) > 1 or v in succ[v]:
                    out.append(sorted(part))
    return out


def find_successors(code):
    """List the next instruction indices for each instruction, jump target before fall-through."""
    index = {address: i for i, (address, _, _) in enumerate(code)}
    succ = []
    for i, (_, m, ops) in enumerate(code):
        after = [i + 1] if i + 1 < len(code) else []
        if m.startswith("j"):
            match = re.match(r"^([0-9a-f]+)\b", ops[0]) if ops else None
            target = index.get(int(match.group(1), 16)) if match else None
            # A conditional jump needs both edges. An instruction without successors cannot belong to a loop.
            if target is None or (m != "jmp" and not after):
                succ.append([])
            else:
                succ.append([target] if m == "jmp" else [target] + after)
        elif m.startswith(("call", "ret", "int3", "hlt", "ud2", "iret")):
            succ.append([])
        else:
            succ.append(after)
    return succ


def function_loops(name, code):
    """Return [(kind, function, address, instructions, listing)] for one function,
    and the number of loops it gave up on.
    code has (address, mnemonic, operands) for each instruction, in the
    listing's order. Loops, entries and places are indices into code."""
    succ = find_successors(code)
    rows, gave_up = [], 0
    parts = components(succ)
    if not parts:
        return rows, gave_up
    before = [[] for _ in code]
    for i, ss in enumerate(succ):
        for s in ss:
            before[s].append(i)
    joins = set(i for i, b in enumerate(before) if len(b) > 1)
    for loop in parts:
        if sum(1 for i in loop if not code[i][1].startswith("nop")) > MAX_LOOP:
            continue
        inside = set(loop)
        # Start at the function entry or wherever control enters the loop
        # from outside. Calls have no outgoing edge here, so also try the
        # instruction after a call. If none qualify, start at the first
        # instruction in the listing for this loop.
        entries = [i for i in loop if i == 0 or any(b not in inside for b in before[i]) or
                   code[i - 1][1].startswith("call")]
        kind, given_up = None, False
        for e in (entries or loop[:1]):
            walk = Walk(code, succ, joins, loop, e).run()
            given_up |= walk.gave_up
            kind = combine_findings(kind, walk.found)
        if kind:
            listing = [(code[i][1] + " " + ",".join(code[i][2])).strip() for i in loop[:MAX_LISTING_INSTRUCTIONS]]
            rows.append((kind, name, code[loop[0]][0], len(loop), " | ".join(listing)))
        elif given_up:
            gave_up += 1
    return rows, gave_up


def object_loops(path, objdump="objdump"):
    """Return the object's loop rows and the number of loops it gave up on.
    A failed disassembly can give an empty list."""
    p = subprocess.run([objdump, "-d", "--no-show-raw-insn", str(path)], capture_output=True, text=True,
                       errors="replace")
    rows, gave_up, name, code = [], 0, None, []

    def flush():
        nonlocal gave_up
        if name and code:
            r, g = function_loops(name, code)
            rows.extend(r)
            gave_up += g
    for line in p.stdout.splitlines():
        m = FUNC_RE.match(line)
        if m:
            flush()
            name, code = m.group(1), []
            continue
        m = INSN_RE.match(line)
        if not m:
            continue
        mnemonic, text = m.group(2), m.group(3).split("#")[0].split("<")[0].strip()
        while mnemonic in PREFIXES and text:
            mnemonic, _, text = text.partition(" ")
            text = text.strip()
        code.append((int(m.group(1), 16), mnemonic, split_operands(text)))
    flush()
    return rows, gave_up


def reader_hash(objdump="objdump"):
    """Return the hash that identifies the reader in the cache.
    Hash this script's bytes and the disassembler's resolved path.
    Include the disassembler's file size and modification time when
    available."""
    place = os.path.realpath(shutil.which(objdump) or objdump)
    try:
        st = os.stat(place)
        tool = "%s %d %d" % (place, st.st_size, st.st_mtime_ns)
    except OSError:
        tool = place
    return hashlib.sha256(Path(__file__).read_bytes() + tool.encode()).hexdigest()


def scan(paths, jobs=8, objdump="objdump", kept=None):
    """Find waits and endless loops in each object, in input order.
    Return a list of (object path, rows, number of loops the walk gave up on)
    and the number of objects served from the cache. Read and update kept if supplied."""
    paths = [str(p) for p in paths]
    reader_id, before = reader_hash(objdump), {}
    if kept:
        try:
            data = json.loads(Path(kept).read_text())
            before = data["objects"] if data["reader"] == reader_id else {}
        except (OSError, ValueError, KeyError, TypeError):
            before = {}                          # none yet, or not whole: every object is read
    marks = [hashlib.sha256(Path(p).read_bytes()).hexdigest() if kept else "" for p in paths]
    todo = [i for i, m in enumerate(marks) if m not in before]
    results = [before.get(m) for m in marks]
    if todo:
        with concurrent.futures.ProcessPoolExecutor(max(1, jobs)) as ex:
            for i, r in zip(todo, ex.map(object_loops, [paths[i] for i in todo], [objdump] * len(todo),
                                         chunksize=8)):
                results[i] = r
    if kept and (todo or len(before) != len(set(marks))):
        whole = Path(str(kept) + ".new")
        whole.write_text(json.dumps({"reader": reader_id, "objects": dict(zip(marks, results))}))
        os.replace(whole, kept)
    return [(p, rows, g) for p, (rows, g) in zip(paths, results)], len(paths) - len(todo)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--jobs", type=int, default=8, help="objects read at once (default: 8)")
    ap.add_argument("--list", metavar="FILE", help="a file with one object path a line")
    ap.add_argument("--kept", metavar="FILE", help="keep each object's rows in FILE, and take them from it "
                                                   "while the object is the same byte for byte")
    ap.add_argument("paths", nargs="*", metavar="OBJECT-OR-FOLDER")
    args = ap.parse_args()
    paths = Path(args.list).read_text().split("\n")[:-1] if args.list else []
    for a in args.paths:
        paths += sorted(Path(a).glob("*.o")) if Path(a).is_dir() else [a]
    if not paths:
        ap.error("no object given")
    total = {"wait": 0, "endless": 0}
    gave_up = 0
    print("kind\tobject\tfunction\tat\tinstructions\tlisting")
    found, held = scan(paths, args.jobs, kept=args.kept)
    for p, rows, g in found:
        gave_up += g
        for kind, name, at, n, text in rows:
            total[kind] += 1
            print("%s\t%s\t%s\t0x%x\t%d\t%s" % (kind, p, name, at, n, text))
    print("%d objects: %d waits, %d endless loops; %d loops grow or pass the walk's bound%s" % (
        len(paths), total["wait"], total["endless"], gave_up,
        "; %d objects the same as last time" % held if args.kept else ""), file=sys.stderr)
    return 0


if __name__ == "__main__":
    sys.exit(main())
