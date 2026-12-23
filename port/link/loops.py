#!/usr/bin/env python3
"""port/link/loops.py: the loops of 32-bit x86 objects that can never end
by themselves.

The game's source was written for a compiler that assumed little. It waits
for another thread by reading plain memory again, with nothing that tells a
compiler the value can change, and it ends three functions with an endless
loop on purpose. An optimising build of today may read such a flag once and
then wait for ever, or drop the endless loop and run on into the next
function. This file finds both in the compiled objects, where it can be
seen what the compiler did:

  wait     a loop with no call in which only a value read again from a
           fixed place outside the stack can change: it ends when another
           thread writes there, as long as the compiler keeps the read
  endless  a loop with no call in which nothing is read again and nothing
           changes: once round it goes round for ever (an endless loop
           written on purpose, or a wait whose read the compiler folded)

How: each loop of a function's control flow that holds no call is followed
from its entries with every register and memory word as an unknown of its
own. A branch on two known numbers goes one way; a branch on an unknown
goes both ways, and the same way every later time the same unknown is
tested. When the walk comes back to a place with every value as it was
there, it can go round for ever. A loop that counts or walks a list never
comes back so: its values grow, and the walk gives it up at a bound. Loops
of more than MAX_LOOP instructions are left out (a wait is short). A store
is taken to change only the place it names. A path through a call or
an indirect jump is not followed (a call may change anything).

It reads objdump's listing only and names no function: port/link.py writes
its rows for the game's objects (loops.tsv), and --compare sets two builds
side by side. By itself:

    python3 port/link/loops.py [--jobs N] [--list FILE] [--kept FILE] OBJECT-OR-FOLDER [...]

An object's rows come from its bytes, this file and the disassembler alone,
so --kept FILE keeps them from one time to the next: an object that is the
same byte for byte is not read again. port/link.py --reuse asks for that.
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
MAX_LOOP = 40           # a longer loop does work of its own and is left out (no-ops not counted)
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
# each condition as (test, sense): je and jne are one test
CONDITIONS = {"e": ("e", True), "z": ("e", True), "ne": ("e", False), "nz": ("e", False),
              "l": ("l", True), "nge": ("l", True), "ge": ("l", False), "nl": ("l", False),
              "le": ("le", True), "ng": ("le", True), "g": ("le", False), "nle": ("le", False),
              "b": ("b", True), "c": ("b", True), "nae": ("b", True), "ae": ("b", False), "nb": ("b", False),
              "nc": ("b", False), "be": ("be", True), "na": ("be", True), "a": ("be", False), "nbe": ("be", False),
              "s": ("s", True), "ns": ("s", False), "p": ("p", True), "np": ("p", False),
              "o": ("o", True), "no": ("o", False)}
WIDTH = {"low": 0xff, "high": 0xff, "word": 0xffff, "full": 0xffffffff}


class GiveUp(Exception):
    """The walk met a value that grows, or its bound of steps."""


def number(v):
    return v[1] if v[0] == "n" else None


def make(*parts):
    """An unknown built from others: ("op", depth, name, parts...)."""
    depth = 1 + max([p[1] for p in parts[1:] if isinstance(p, tuple) and p[0] == "op"] or [0])
    if depth > MAX_DEPTH:
        raise GiveUp()
    return ("op", depth) + parts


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
    """The registers, the memory words written so far, the last compare, and
    which way each unknown test went."""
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
        v = self.regs.get(full, ("in", full))
        if part == "full":
            return v
        if v[0] == "op" and v[2] == "part" and v[3] == part:
            return v[4]
        if v[0] == "n":
            return ("n", (v[1] >> 8 if part == "high" else v[1]) & WIDTH[part])
        return make("read", part, v)

    def set_reg(self, name, value):
        full, part = REG32.get(name, (name, "full"))
        if part != "full":
            old = self.regs.get(full, ("in", full))
            if old[0] == "n" and value[0] == "n" and part != "high":
                value = ("n", (old[1] & ~WIDTH[part] & 0xffffffff) | (value[1] & WIDTH[part]))
            else:
                if old[0] == "op" and old[2] == "part" and old[3] == part:
                    old = old[5]
                value = make("part", part, value, old)
        if value == ("in", full):
            self.regs.pop(full, None)
        else:
            self.regs[full] = value


def address(state, text):
    """A memory operand's place as a value, or None when the text is none."""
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
    depth = 1 + max([v[1] for v, k in terms if v[0] == "op"] or [0])
    if depth > MAX_DEPTH:
        raise GiveUp()
    return ("at", depth, seg or "", total, tuple(terms))


def on_stack(place):
    return any(v in (("in", "ebp"), ("in", "esp")) for v, k in place[4])


def read(state, text, reads=None, mask=0xffffffff):
    """An operand's value; a read of memory outside the stack goes to reads."""
    if text.startswith("$"):
        try:
            return ("n", int(text[1:], 16) & mask)
        except ValueError:
            return ("in", text)
    if text.startswith("%") and ":" not in text:
        return state.reg(text[1:])
    place = address(state, text)
    if place is None:
        return ("in", text)
    if place in state.mem:
        return state.mem[place]
    value = make("load", place[2:]) if place[1] == 1 else ("op", place[1], "load", place[2:])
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
    for o in operands:
        if o.startswith("%") and o[1:] in REG32:
            return WIDTH[REG32[o[1:]][1]]
    return {"b": 0xff, "w": 0xffff}.get(mnemonic[-1:], 0xffffffff) if mnemonic[:3] in ("cmp", "tes", "mov") \
        else 0xffffffff


def condition(mnemonic, stem):
    c = mnemonic[len(stem):]
    return CONDITIONS.get(c)


def step(state, mnemonic, operands, reads):
    """Carries out one instruction that is no jump. A conditional move or a
    condition taken as a value is the caller's (it may go both ways)."""
    m, ops = mnemonic, operands
    if m.startswith(("nop", "pause", "endbr", "fwait", "lfence", "mfence", "sfence")) or \
            (m in ("xchg", "lea") and len(ops) == 2 and ops[0].strip("()") == ops[1]):
        return
    mask = operand_mask(m, ops)
    if m.startswith(("cmp", "test")) and len(ops) == 2 and not m.startswith("cmpxchg"):
        state.flags = (("cmp" if m[0] == "c" else "test"), read(state, ops[0], reads, mask),
                       read(state, ops[1], reads, mask), mask)
        return
    if m.startswith(("ucomis", "comis")) and len(ops) == 2:
        state.flags = (m, read(state, ops[0], reads), read(state, ops[1], reads), 0)
        return
    if m.startswith("mov") and len(ops) == 2 and not m.startswith(("movs ", "movsl ")):
        value = read(state, ops[0], reads, mask)
        if m.startswith(("movz", "movs")) and len(m) == 6 and m[:4] in ("movz", "movs"):       # movzbl, movswl
            size = 0xff if m[4] == "b" else 0xffff
            if number(value) is not None:
                value = ("n", (signed(number(value) & size, size) if m[3] == "s" else number(value) & size)
                         & 0xffffffff)
            else:
                value = make(m, value)
        write(state, ops[1], value)
        return
    if m.startswith("lea") and len(ops) == 2:
        place = address(state, ops[0])
        if place is None:
            raise GiveUp()
        if not place[4]:
            write(state, ops[1], ("n", place[3]))
        elif place[3] == 0 and len(place[4]) == 1 and place[4][0][1] == 1:
            write(state, ops[1], place[4][0][0])
        else:
            write(state, ops[1], make("lea", place[2:]) if place[1] == 1 else
                  ("op", place[1], "lea", place[2:]))
        return
    if m.startswith(("xor", "sub", "pxor")) and len(ops) == 2 and ops[0] == ops[1]:
        write(state, ops[1], ("n", 0))
        state.flags = ("cmp", ("n", 0), ("n", 0), 0xffffffff)
        return
    base = m[:-1] if m[-1:] in "bwl" and m[:-1] in ("add", "sub", "and", "or", "xor", "inc", "dec") else m
    if base in ("add", "sub", "and", "or", "xor", "inc", "dec") and ops:
        b = ("n", 1) if len(ops) == 1 else read(state, ops[0], reads, mask)
        a = read(state, ops[-1], reads, mask)
        x, y = number(a), number(b)
        if x is not None and y is not None:
            r = ("n", {"add": x + y, "inc": x + y, "sub": x - y, "dec": x - y, "and": x & y, "or": x | y,
                       "xor": x ^ y}[base] & mask)
        elif base in ("and", "or") and a[0] == "op" and a[2:4] == (base, b):
            r = a                                       # the same bits set or kept again
        else:
            r = make(base, b, a)
        write(state, ops[-1], r)
        state.flags = ("cmp", ("n", 0), r, mask)
        return
    # anything else (the rest of the integer and all of the floating-point
    # instructions): what it writes is built from what it reads and held
    parts = [read(state, o, reads) for o in ops]
    grown = make(m, *(parts or [state.regs.get("other", ("in", "other"))]))
    if m.startswith("f") or not ops:                    # the x87 stack, string and one-word instructions
        state.regs["other"] = make(m, grown, state.regs.get("other", ("in", "other")))
    if m.startswith(("mul", "div", "idiv")) or (m.startswith("imul") and len(ops) == 1) or m in ("cltd", "cwtl", "cdq"):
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
    """The registers the loop never writes whose last write before it (in the
    listing's order) puts a known number there: {register: value}."""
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
                    held[full] = ("n", int(ops[0][1:], 16) & 0xffffffff)
                elif m in ("xor", "xorl", "sub") and ops[0] == ops[1]:
                    held[full] = ("n", 0)
        if len(done) >= 8:
            break
    return held


def registers_written(m, ops):
    """The whole registers an instruction may write (more than it does, for
    the ones that write none of their operands)."""
    if m.startswith(("cmp", "test", "j", "nop", "push")) or not ops:
        return {"eax", "edx"} if m in ("cltd", "cwtl", "cdq") else set()
    out = set()
    if ops[-1].startswith("%") and ops[-1][1:] in REG32:
        out.add(REG32[ops[-1][1:]][0])
    if m.startswith(("mul", "div", "idiv")) or (m.startswith("imul") and len(ops) == 1):
        out |= {"eax", "edx"}
    if m.startswith("xchg") and ops[0][1:] in REG32:
        out.add(REG32[ops[0][1:]][0])
    return out


def walk(code, succ, loop, entry):
    """Follows the loop from one entry. "endless", "wait" or None, and whether
    the walk stopped at its bound."""
    inside = set(loop)
    found, gave_up, steps = None, False, 0
    # each item: the place, the state, and the path: (place, state's key, reads, tests since)
    start = State()
    start.regs.update(constants_before(code, loop))
    pending = [(entry, start, ())]
    seen = set()
    while pending:
        at, state, path = pending.pop()
        while True:
            if at not in inside:
                break
            steps += 1
            if steps > MAX_STEPS:
                return found, True
            address_, m, ops = code[at]
            if len(succ[at]) != 1 or at == entry or at in JOINS.get(id(code), ()):
                key = (at, state.key())
                for i, (k, r, t) in enumerate(path):
                    if k == key:
                        reads = set().union(*[p[1] for p in path[i:]])
                        tests = [x for p in path[i:] for x in p[2]]
                        kind = "wait" if any(mentions(x, reads) for x in tests) else "endless"
                        if kind == "endless" or found is None:
                            found = kind
                        break
                else:
                    whole = (key, frozenset(state.went.items()))
                    if whole in seen:
                        break
                    seen.add(whole)
                    path = path + ((key, set(), []),)
                    i = None
                if i is not None:
                    break
            reads, tests = path[-1][1], path[-1][2]
            try:
                if m.startswith("j"):
                    if m == "jmp":
                        at = succ[at][0] if succ[at] else -1
                        continue
                    cond = condition(m, "j")
                    if cond is None or len(succ[at]) < 2:
                        raise GiveUp()
                    ways = choose(state, cond)
                    tests.append(state.flags)
                    target, after = succ[at]
                    nexts = [(target if w == cond[1] else after, w) for w in ways]
                    if len(nexts) == 2:
                        other = State(state)
                        other.went[(state.flags, cond[0])] = nexts[1][1]
                        pending.append((nexts[1][0], other, tuple((k, set(r), list(t)) for k, r, t in path)))
                        state.went[(state.flags, cond[0])] = nexts[0][1]
                    at = nexts[0][0]
                    continue
                if m.startswith(("set", "cmov")):
                    cond = condition(m, "set" if m[0] == "s" else "cmov")
                    if cond is None:
                        raise GiveUp()
                    ways = choose(state, cond)
                    tests.append(state.flags)
                    for w in ways[1:]:
                        other = State(state)
                        other.went[(state.flags, cond[0])] = w
                        take(other, m, ops, w == cond[1], reads)
                        pending.append((at + 1, other, tuple((k, set(r), list(t)) for k, r, t in path)))
                    if len(ways) == 2:
                        state.went[(state.flags, cond[0])] = ways[0]
                    take(state, m, ops, ways[0] == cond[1], reads)
                else:
                    step(state, m, ops, reads)
            except GiveUp:
                gave_up = True
                break
            at = succ[at][0] if succ[at] else -1
    return found, gave_up and found is None


def take(state, mnemonic, ops, yes, reads):
    """A set or a conditional move whose condition is decided."""
    if mnemonic.startswith("set"):
        write(state, ops[-1], ("n", int(yes)))
    elif yes:
        write(state, ops[1], read(state, ops[0], reads))


def choose(state, cond):
    """The ways a condition can go here: the test's truth values."""
    known = outcome(state.flags, cond[0])
    if known is None:
        known = state.went.get((state.flags, cond[0]))
    return [True, False] if known is None else [bool(known)]


JOINS = {}


def components(succ):
    """The strongly connected parts of the flow with a cycle (Tarjan's, with
    its own stack)."""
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


def function_loops(name, code):
    """[(kind, function, address, instructions, listing)] for one function,
    and how many of its loops the walk gave up on."""
    index = dict((a, i) for i, (a, m, o) in enumerate(code))
    succ = []
    for i, (a, m, ops) in enumerate(code):
        after = [i + 1] if i + 1 < len(code) else []
        if m.startswith("j"):
            t = re.match(r"^([0-9a-f]+)\b", ops[0]) if ops else None
            target = [index[int(t.group(1), 16)]] if t and int(t.group(1), 16) in index else []
            succ.append(target if m == "jmp" else (target + after if target and after else []))
        elif m.startswith(("call", "ret", "int3", "hlt", "ud2", "iret")):
            succ.append([])
        else:
            succ.append(after)
    rows, gave_up = [], 0
    parts = components(succ)
    if not parts:
        return rows, gave_up
    before = [[] for _ in code]
    for i, ss in enumerate(succ):
        for s in ss:
            before[s].append(i)
    JOINS.clear()
    JOINS[id(code)] = set(i for i, b in enumerate(before) if len(b) > 1)
    for loop in parts:
        if sum(1 for i in loop if not code[i][1].startswith("nop")) > MAX_LOOP:
            continue
        inside = set(loop)
        # entered from outside the loop, from a call inside it, or (no such
        # place in the listing) at its first instruction
        entries = [i for i in loop if i == 0 or any(b not in inside for b in before[i]) or not before[i] or
                   code[i - 1][1].startswith("call")]
        kind = None
        for e in (entries or loop[:1]):
            k, g = walk(code, succ, loop, e)
            gave_up += g
            if k == "endless" or (k and kind is None):
                kind = k
        if kind:
            rows.append((kind, name, code[loop[0]][0], len(loop),
                         " | ".join((code[i][1] + " " + ",".join(code[i][2])).strip() for i in loop[:16])))
    return rows, gave_up


def object_loops(path, objdump="objdump"):
    """The rows of every function of one object, and the loops given up."""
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


def reader(objdump="objdump"):
    """What reads the objects, as one word that changes with it: this file's
    own bytes and the disassembler's file (its real place, size and time)."""
    place = os.path.realpath(shutil.which(objdump) or objdump)
    try:
        st = os.stat(place)
        tool = "%s %d %d" % (place, st.st_size, st.st_mtime_ns)
    except OSError:
        tool = place
    return hashlib.sha256(Path(__file__).read_bytes() + tool.encode()).hexdigest()


def scan(paths, jobs=8, objdump="objdump", kept=None):
    """([(object path, [rows], loops given up)] for every object, in order;
    how many of them the file kept already held). The file, when one is
    named, is written again with what these objects gave."""
    paths = [str(p) for p in paths]
    by, before = reader(objdump), {}
    if kept:
        try:
            data = json.loads(Path(kept).read_text())
            before = data["objects"] if data["reader"] == by else {}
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
        whole.write_text(json.dumps({"reader": by, "objects": dict(zip(marks, results))}))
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
