#!/usr/bin/env python3
"""port/compat/plain_waits.py: the game's loops that wait for another thread by reading plain memory.

    python3 port/compat/plain_waits.py                       # every game file, a minute
    python3 port/compat/plain_waits.py --files src/FILE.cpp

clang's optimiser reads such memory once, ahead of the loop, and the loop never ends; Microsoft's compiler reads it on
every turn. compat/msvc.h declares the functions with a real wait PORT_WAITS, which keeps clang from optimising them.

A wait is looked for in clang's own intermediate code, before the optimiser has run: a cycle
- without a call that may write memory, and without a volatile or an atomic access,
- whose ways out depend on what it reads alone, and not on a value it changes,
- that writes nothing it could read itself.
LLVM's opt first puts local variables into registers and small functions into their callers. The exit status is 1 for a
wait that neither msvc.h declares nor HARMLESS explains, and for a file that cannot be read."""

import argparse
import concurrent.futures
import re
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]

HARMLESS = {
    "simulation_world_dispose": "an empty last view leaves the count as it is, so the console's loop would not end either",
    "online_tasks_dispose_all": "it frees the tasks itself; with a count of tasks and none in use the console's loop "
                                "would not end either",
}

# names in the intermediate code: of a value, a function, a block
VALUE = r'%(?:"[^"]+"|[-\w$.]+)'
FUNCTION = r'@(?:"[^"]+"|[\w$.?@]+)'
BLOCK = r'"[^"]+"|[-\w$.]+'
GLOBAL_PLACE = re.compile(r'^(?:getelementptr inbounds \(.*)?' + FUNCTION)
SPECIAL_ACCESS = re.compile(r"\b(?:volatile|atomicrmw|cmpxchg|fence)\b|\b(?:load|store) atomic\b")
CALL = re.compile(r"\bcall\b[^@]*?(%s)?\(" % FUNCTION)
HARMLESS_CALL = re.compile(r"@llvm\.(?:dbg|lifetime|assume|fabs|sqrt|ctpop|umin|umax|smin|smax|abs)")
# what makes a cycle's own work visible, and no more
PASSES = "function(sroa,simplifycfg),cgscc(inline,function-attrs),function(sroa,simplifycfg,instsimplify)"


def cycles(nodes, following):
    """The sets of nodes that lie on a common cycle (Tarjan's strongly connected components)."""
    index, low, stack, waiting, found = {}, {}, [], set(), []

    def enter(node):
        index[node] = low[node] = len(index)
        stack.append(node)
        waiting.add(node)
        return node, iter(following[node])

    for root in nodes:
        work = [enter(root)] if root not in index else []
        while work:
            node, rest = work[-1]
            other = next((n for n in rest if n in nodes and (n not in index or n in waiting)), None)
            if other is None:
                work.pop()
                if work:
                    low[work[-1][0]] = min(low[work[-1][0]], low[node])
                if low[node] == index[node]:
                    part = set()
                    while node not in part:
                        part.add(stack.pop())
                    waiting -= part
                    if len(part) > 1 or node in following[node]:
                        found.append(part)
            elif other in index:
                low[node] = min(low[node], index[other])
            else:
                work.append(enter(other))
    return found


class Code:
    """One function's intermediate code: its blocks, which block follows which, and where each value is made.
    readers: the functions that write no memory."""

    def __init__(self, lines, readers):
        self.readers, self.blocks, name = readers, {"": []}, ""
        for line in lines[1:-1]:
            label = re.match("^(%s):" % BLOCK, line)
            if label:
                name = label.group(1)
                self.blocks[name] = []
            elif self.blocks[name] and self.blocks[name][-1].startswith("switch ") and "]" not in self.blocks[name][-1]:
                self.blocks[name][-1] += " " + line.strip()
            elif line.strip():
                self.blocks[name].append(line.strip())
        self.following = {block: re.findall("label %%(%s)" % BLOCK, code[-1]) if code else []
                          for block, code in self.blocks.items()}
        self.made = {}   # a value: (its block, the text that makes it)
        for block, code in self.blocks.items():
            for text in code:
                m = re.match("(%s) = (.*)" % VALUE, text)
                if m:
                    self.made[m.group(1)] = block, m.group(2)

    def called_reader(self, text):
        """whether the text calls a function that writes no memory"""
        m = CALL.search(text)
        return bool(m) and m.group(1) in self.readers

    def may_write(self, text):
        """whether the text does something after which plain memory has to be read again"""
        return bool(SPECIAL_ACCESS.search(text)) or \
            bool(CALL.search(text)) and not HARMLESS_CALL.search(text) and not self.called_reader(text)

    def waits(self):
        """for each wait the texts that read what it waits for"""
        return self.waits_in({block for block, code in self.blocks.items() if not any(map(self.may_write, code))})

    def waits_in(self, nodes):
        found = []
        for part in cycles(nodes, self.following):
            # what a loop keeps from turn to turn enters at its head; a value put together elsewhere in it, such as an
            # inner loop's count, starts anew
            heads = [block for block in part
                     if any(block in self.following[other] for other in self.blocks if other not in part)]
            reads = self.reads_of_exits(part, heads)
            if reads and not self.writes_what(part, reads):
                found.append(reads)
            elif len(part) > 1 and heads:
                # a wait may lie inside a loop that does other work
                found += self.waits_in(part - {heads[0]})
        return found

    def reads_of_exits(self, part, heads):
        """The reads that the ways out of a cycle depend on; none where they depend on a value it changes."""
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

    def writes_what(self, part, reads):
        """whether a cycle writes something that one of these reads could read"""
        places = [re.search(r"ptr (.*?), align", text).group(1) if text.startswith("load") else "" for text in reads]
        all_global = all(map(GLOBAL_PLACE.match, places))
        for text in (text for block in part for text in self.blocks[block] if text.startswith("store")):
            m = re.match(r"store .*?, ptr (.*?), align", text)
            if not m or m.group(1) in places:
                return True
            own_local = self.made.get(m.group(1), ("", ""))[1].startswith("alloca")
            if not own_local and not (all_global and GLOBAL_PLACE.match(m.group(1))):
                return True
        return False


def attributes_of(text):
    """each function's attributes"""
    groups = dict(re.findall(r"^attributes (#\d+) = \{(.*)\}", text, re.M))
    heads = re.findall(r"^define .*?(%s)\(.*?\) .*?(#\d+)" % FUNCTION, text, re.M)
    return {name: groups.get(group, "") for name, group in heads}


def file_waits(probe, args, path):
    """(what went wrong or "", [(the function, the line)], the functions msvc.h keeps from the optimiser)"""
    command = [word for word in probe.command(args, path, ROOT / "build" / "port") if word != "-fsyntax-only"]
    made = subprocess.run(command[:-1] + ["-O1", "-Xclang", "-disable-llvm-passes", "-gline-tables-only", "-S", "-emit-llvm",
                                          command[-1], "-o", "-"], cwd=ROOT, capture_output=True, text=True, errors="replace")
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
    """a function's own name out of its decorated one"""
    name = re.sub(r'^@"?\??|@@.*|"$', "", name)
    m = re.match(r"_Z(\d+)", name)
    return name[m.end():m.end() + int(m.group(1))] if m else name


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--files", nargs="+", metavar="FILE", help="only these (default: src/*.cpp)")
    ap.add_argument("--jobs", type=int, default=8, help="files read at once (default: 8)")
    args = ap.parse_args()
    sys.path.insert(0, str(ROOT / "port"))
    import probe
    probe.ensure_shims()
    settings = probe.settings(compiler="clang")
    files = args.files or sorted(str(path.relative_to(ROOT)) for path in (ROOT / "src").glob("*.cpp"))
    with concurrent.futures.ThreadPoolExecutor(args.jobs) as pool:
        results = list(zip(files, pool.map(lambda path: file_waits(probe, settings, path), files)))
    rows, unexplained = [], 0
    for path, (_, found, kept) in results:
        for name, line in found:
            why = "kept from the optimiser (msvc.h)" if name in kept else HARMLESS.get(short_name(name))
            unexplained += why is None
            rows.append("  %s:%d %s: %s" % (path, line, short_name(name), why or
                                            "NOT LISTED: an optimised build may never leave it"))
    waiting = {name for _, (_, found, _) in results for name, _ in found}
    idle = sorted({name for _, (_, _, kept) in results for name in kept} - waiting)
    unread = [(path, error) for path, (error, _, _) in results if error]
    print("loops that wait on plain memory: %d in %d files, %d not listed; %d files not read"
          % (len(rows), len(files), unexplained, len(unread)))
    for row in rows + ["  kept from the optimiser without such a loop: " + short_name(name) for name in idle] + \
            ["  %s: %s" % one for one in unread]:
        print(row)
    return 1 if unexplained or unread else 0


if __name__ == "__main__":
    sys.exit(main())
