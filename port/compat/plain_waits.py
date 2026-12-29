#!/usr/bin/env python3
"""port/compat/plain_waits.py: finds the game's loops that wait for another thread by reading plain memory.

    python3 port/compat/plain_waits.py                       # every game file, a minute
    python3 port/compat/plain_waits.py --files src/FILE.cpp

Microsoft's compiler reads the memory on every iteration. Clang can move the read before the loop,
so the loop never sees an update. compat/msvc.h marks functions that need these waits with PORT_WAITS
to keep clang from optimising them.

The search takes clang's unoptimized intermediate code, in which LLVM's opt has put local variables into registers and the
bodies of small functions in the place of their calls. The search reports a possible wait if
- it finds no call that may write memory and no volatile or atomic access,
- it traces an exit condition to a read and none of the exit conditions lead back to a phi at a loop entry,
- it finds no store that may change what the exit conditions read.

The last test compares addresses as text. It assumes that different expressions for global addresses
refer to separate places.

Start with file_waits to see how a file is prepared for the search. Follow Code.waits_in to see how a loop is judged.

The exit status is 1 if a file cannot be read or a wait has neither PORT_WAITS nor an entry in HARMLESS."""

import argparse
import concurrent.futures
import re
import shutil
import subprocess
import sys
from pathlib import Path

from components import components

ROOT = Path(__file__).resolve().parents[2]
sys.path.append(str(ROOT / "tools"))
import source_tree  # noqa: E402

# Loops that look like a wait and are none: the function, and why clang may do with it what it likes
HARMLESS = {
    "simulation_world_dispose":
        "an empty last view leaves the count as it is, so the console's loop would not end either",
    "online_tasks_dispose_all": "it frees the tasks itself; with a count of tasks and none in use the console's loop "
                                "would not end either",
}

# Names in the intermediate code: of a value, a function, a block
VALUE = r'%(?:"[^"]+"|[-\w$.]+)'
FUNCTION = r'@(?:"[^"]+"|[\w$.?@]+)'
BLOCK = r'"[^"]+"|[-\w$.]+'
# The address of a global variable, or of a part of one
GLOBAL_PLACE = re.compile(r'^(?:getelementptr inbounds \(.*)?' + FUNCTION)
SPECIAL_ACCESS = re.compile(r"\b(?:volatile|atomicrmw|cmpxchg|fence)\b|\b(?:load|store) atomic\b")
CALL = re.compile(r"\bcall\b[^@]*?(%s)?\(" % FUNCTION)
# LLVM's own functions that write no memory of the program's
HARMLESS_CALL = re.compile(r"@llvm\.(?:dbg|lifetime|assume|fabs|sqrt|ctpop|umin|umax|smin|smax|abs)")
# opt's passes: just those that show what a loop itself does
PASSES = "function(sroa,simplifycfg),cgscc(inline,function-attrs),function(sroa,simplifycfg,instsimplify)"


def cycles(nodes, following):
    """Return the loops among some nodes: groups in which every node can be reached from every other.
    following[node] has the nodes that come right after a node. Paths go only through the given nodes. Each group is as large
    as it can be, and a node alone is one if it follows itself."""
    groups = components(nodes, lambda node: [other for other in following[node] if other in nodes])
    return [set(group) for group in groups if len(group) > 1 or group[0] in following[group[0]]]


class Code:
    """One function's intermediate code.

    blocks has the instructions of each block by its name, and following the blocks to which each one can go on. made has
    the block and the text that make each value. readers are the functions that write no memory."""

    def __init__(self, lines, readers):
        self.readers, self.blocks, name = readers, {"": []}, ""     # (the first block may have no name)
        for line in lines[1:-1]:
            label = re.match("^(%s):" % BLOCK, line)
            if label:
                name = label.group(1)
                self.blocks[name] = []
                continue
            block = self.blocks[name]
            if block and block[-1].startswith("switch ") and "]" not in block[-1]:
                block[-1] += " " + line.strip()                     # (a switch goes over several lines)
            elif line.strip():
                block.append(line.strip())
        self.following = {block: re.findall("label %%(%s)" % BLOCK, code[-1]) if code else []
                          for block, code in self.blocks.items()}
        self.made = {}
        for block, code in self.blocks.items():
            for text in code:
                m = re.match("(%s) = (.*)" % VALUE, text)
                if m:
                    self.made[m.group(1)] = block, m.group(2)

    def called_reader(self, text):
        """Whether an instruction calls a function that writes no memory."""
        m = CALL.search(text)
        return bool(m) and m.group(1) in self.readers

    def rules_out_wait(self, text):
        """Whether an instruction is no part of a wait on plain memory: a volatile or atomic access, or a call that may write
        memory. may_change_exit_reads looks at ordinary stores."""
        if SPECIAL_ACCESS.search(text):
            return True
        call = CALL.search(text)
        return call is not None and call.group(1) not in self.readers and not HARMLESS_CALL.search(text)

    def waits(self):
        """Return the waits of the function, each as the list of instructions that read what ends it."""
        return self.waits_in({block for block, code in self.blocks.items()
                              if not any(map(self.rules_out_wait, code))})

    def waits_in(self, nodes):
        """Return the waits among some blocks, each as the list of instructions that read what ends it. If a loop is none,
        look for a smaller one inside it: without one of the blocks through which it is entered."""
        found = []
        for part in cycles(nodes, self.following):
            # A head is a block that execution can enter from outside the cycle.
            # An LLVM phi instruction picks a value according to which block ran just before it.
            # At a head it can pass a value from one iteration to the next.
            # Elsewhere in the cycle it may belong to an inner loop.
            heads = [block for block in part
                     if any(block in self.following[other] for other in self.blocks if other not in part)]
            reads = self.reads_of_exits(part, heads)
            if reads and not self.may_change_exit_reads(part, reads):
                found.append(reads)
            elif len(part) > 1 and heads:
                # a wait may lie inside a loop that does other work
                found += self.waits_in(part - {heads[0]})
        return found

    def reads_of_exits(self, part, heads):
        """Follow the conditions that end a loop back to the loads and the calls of readers in it, and return these.
        Return an empty list if a condition depends on a phi at a head. That may be a value that one turn hands to the next,
        so the loop may count or walk on by itself."""
        exits = [block for block in part if any(other not in part for other in self.following[block])]
        pending = [m.group(1) for m in (re.match(r"(?:br i1|switch i\d+) (%s)" % VALUE, self.blocks[block][-1])
                                        for block in exits) if m]
        reads, seen = [], set()
        while pending:
            value = pending.pop()
            block, text = self.made.get(value, (None, ""))
            if value in seen or block not in part:
                continue
            seen.add(value)
            if text.startswith("phi") and block in heads:
                return []
            if text.startswith("load") or self.called_reader(text):
                reads.append(text)
            pending += re.findall(VALUE, text)
        return reads

    def may_change_exit_reads(self, part, reads):
        """Whether a store in a loop might change what the conditions that end it read.
        Compare addresses as text. Return True if a load or store address cannot be read or a store address
        matches a load address.
        Ignore other stores directly to local variables. If every read is a load from a global variable,
        also ignore stores to other global addresses. This assumes that different address expressions
        for globals refer to separate places. A call to a reader prevents that assumption."""
        loads = [re.search(r"ptr (.*?), align", text) for text in reads if text.startswith("load")]
        if None in loads:
            return True
        places = [load.group(1) for load in loads]
        all_global = len(loads) == len(reads) and all(map(GLOBAL_PLACE.match, places))
        for text in (text for block in part for text in self.blocks[block] if text.startswith("store")):
            m = re.match(r"store .*?, ptr (.*?), align", text)
            if not m or m.group(1) in places:
                return True
            own_local = self.made.get(m.group(1), ("", ""))[1].startswith("alloca")
            if not own_local and not (all_global and GLOBAL_PLACE.match(m.group(1))):
                return True
        return False


def attributes_of(text):
    """Return {function: its attributes as text} for the functions written out in the intermediate code."""
    groups = dict(re.findall(r"^attributes (#\d+) = \{(.*)\}", text, re.M))
    heads = re.findall(r"^define .*?(%s)\(.*?\) .*?(#\d+)" % FUNCTION, text, re.M)
    return {name: groups.get(group, "") for name, group in heads}


def file_waits(probe, args, path):
    """Find the waits on plain memory in one game file. Return an error message or "", a list of (function, line) for the
    waits, and the set of functions that msvc.h keeps from the optimizer."""
    command = [word for word in probe.command(args, path, ROOT / "build" / "port") if word != "-fsyntax-only"]
    made = subprocess.run(command[:-1] + ["-O1", "-Xclang", "-disable-llvm-passes", "-gline-tables-only",
                                          "-S", "-emit-llvm", command[-1], "-o", "-"],
                          cwd=ROOT, capture_output=True, text=True, errors="replace")
    if made.returncode:
        return "does not compile", [], set()
    kept = {name for name, attributes in attributes_of(made.stdout).items() if "optnone" in attributes}
    # opt would leave these functions as they are
    text = re.sub(r"^(attributes .*?)\boptnone\b", r"\1", made.stdout, flags=re.M)
    text = re.sub(r"^(attributes .*?)\bnoinline\b", r"\1", text, flags=re.M)
    done = subprocess.run([shutil.which("opt") or "opt-18", "-S", "-passes=" + PASSES], cwd=ROOT, input=text,
                          capture_output=True, text=True, errors="replace")
    if done.returncode:
        return "opt: " + done.stderr.strip()[:200], [], set()
    readers = {name for name, attributes in attributes_of(done.stdout).items()
               if "memory(" in attributes and "write" not in re.search(r"memory\(([^)]*)", attributes).group(1)}
    lines = dict(re.findall(r"^(!\d+) = (?:distinct )?!DILocation\(line: (\d+)", done.stdout, re.M))
    found = []
    for function in re.findall(r"^define .*?^}$", done.stdout, re.M | re.S):
        name = re.search(r"(%s)\(" % FUNCTION, function).group(1)
        for reads in Code(function.split("\n"), readers).waits():
            at = [int(lines[mark]) for text in reads for mark in re.findall(r"!dbg (!\d+)", text) if mark in lines]
            found.append((name, min((line for line in at if line), default=0)))
    return "", found, kept


def short_name(name):
    """Return the function's name out of the decorated one. Behind a method's stands its class, as Microsoft writes it."""
    name = re.sub(r'^@"?\??|@@.*|"$', "", name)
    m = re.match(r"_Z(\d+)", name)
    return name[m.end():m.end() + int(m.group(1))] if m else name


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--files", nargs="+", metavar="FILE", help="only these (default: every game file)")
    ap.add_argument("--jobs", type=int, default=8, help="files read at once (default: 8)")
    args = ap.parse_args()
    sys.path.insert(0, str(ROOT / "port"))
    import probe
    probe.ensure_shims()
    settings = probe.settings(compiler="clang")
    files = args.files or source_tree.sources()
    with concurrent.futures.ThreadPoolExecutor(args.jobs) as pool:
        results = list(zip(files, pool.map(lambda path: file_waits(probe, settings, path), files)))
    rows, unexplained = [], 0
    for path, (_, found, kept) in results:
        for name, line in found:
            why = "kept from the optimizer (msvc.h)" if name in kept else HARMLESS.get(short_name(name))
            unexplained += why is None
            rows.append("  %s:%d %s: %s" % (path, line, short_name(name), why or
                                            "NOT LISTED: an optimized build may never leave it"))
    waiting = {name for _, (_, found, _) in results for name, _ in found}
    idle = sorted({name for _, (_, _, kept) in results for name in kept} - waiting)
    unread = [(path, error) for path, (error, _, _) in results if error]
    print("loops that wait on plain memory: %d in %d files, %d not listed; %d files not read"
          % (len(rows), len(files), unexplained, len(unread)))
    for row in rows + ["  kept from the optimizer without such a loop: " + short_name(name) for name in idle] + \
            ["  %s: %s" % one for one in unread]:
        print(row)
    return 1 if unexplained or unread else 0


if __name__ == "__main__":
    sys.exit(main())
