#!/usr/bin/env python3
"""port/compat/start_order_test.py: whether the order in which the files' start-up code runs can matter in the port.

    python3 port/compat/start_order_test.py --tag TAG

The console runs global constructors in link order. The port groups them
by source file in filename order. A constructor that reads a global from
another file may get a different value.

Run the Linux image from port/link.py with the game files in their original,
reversed and shuffled orders. Compare .data and .bss at entry to main.
Ignore names beginning with port_ or _port_ and the C++ exception pool.
Both Windows builds use the same constructor list.

First check that the test detects the dependency in SMALL, where the
constructor of first reads second.

Needs Linux, nm and clang with a 32-bit host C library. Exit 0 if the checks
pass, 1 for a failed check, or 2 if build/port/TAG/image-run.elf is missing."""

import argparse
import bisect
import ctypes
import os
import random
import re
import signal
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
TRACE_ME, CONTINUE, NO_RANDOM_PLACES = 0, 7, 0x0040000
BREAKPOINT = b"\xcc"
LIBC = ctypes.CDLL(None, use_errno=True)
LIBC.ptrace.argtypes = [ctypes.c_long, ctypes.c_long, ctypes.c_void_p, ctypes.c_void_p]

SMALL = {
    "a": "extern int second; struct s { int value; s() : value(second + 1) {} }; s first;\n",
    "b": "int made(); int second = made();\n",
    "c": "int made() { return 7; }\nint main() { return 0; }\n",
}


def start_traced(path):
    """Starts the program with this one as its tracer, fixed addresses, no output and none of the port's settings.
    Returns its process number; it stops at its first instruction."""
    process = os.fork()
    if process:
        return process
    LIBC.personality(NO_RANDOM_PLACES)
    LIBC.ptrace(TRACE_ME, 0, None, None)
    nothing = os.open(os.devnull, os.O_RDWR)
    for stream in range(3):
        os.dup2(nothing, stream)
    os.execve(path, [str(path)], {name: value for name, value in os.environ.items()
                                  if not name.startswith(("HALO2", "DISPLAY", "WAYLAND"))})


def read_at(memory, address, size):
    """SIZE bytes of a traced program's memory."""
    memory.seek(address)
    return memory.read(size)


class Program:
    """A 32-bit Linux program: its bytes, its list of start-up functions and its variables."""

    def __init__(self, path, game):
        self.data = Path(path).read_bytes()
        # Read the ELF section table offset, entry size, count and section name table index.
        at, = struct.unpack_from("<I", self.data, 32)
        width, count, names = struct.unpack_from("<HHH", self.data, 46)
        heads = [struct.unpack_from("<10I", self.data, at + width * i) for i in range(count)]
        section_name = lambda h: self.data[heads[names][4] + h[0]:
                                           self.data.index(b"\0", heads[names][4] + h[0])].decode()
        array = next(h for h in heads if section_name(h) == ".init_array")
        self.at = array[4]
        self.order = list(struct.unpack_from("<%dI" % (array[5] // 4), self.data, self.at))
        self.places = [(h[3], h[5]) for h in heads if section_name(h) in (".data", ".bss")]
        functions, self.variables, sizes = {}, [], {}
        for line in subprocess.run(["nm", "-S", path], capture_output=True, text=True, check=True).stdout.splitlines():
            row = line.split()
            if row[-2] in "tT":
                functions[int(row[0], 16)] = row[-1]
                if row[-1] == "main":
                    self.main = int(row[0], 16)
            elif row[-2] in "dDbB":
                self.variables.append((int(row[0], 16), row[-1]))
                sizes[row[-1]] = int(row[1], 16) if len(row) == 4 else 0
        self.variables.sort()
        self.starts = [a for a, _ in self.variables]
        self.slots = [i for i, a in enumerate(self.order) if re.match(game, functions.get(a, ""))]

    def run(self, path, turn):
        """Runs a copy of the program with the selected constructors in the order given by turn.
        Each index in turn selects an entry in self.slots. Returns the address and bytes
        of each data section at entry to main."""
        order, data = list(self.order), bytearray(self.data)
        for slot, other in zip(self.slots, turn):
            order[slot] = self.order[self.slots[other]]
        struct.pack_into("<%dI" % len(order), data, self.at, *order)
        path.write_bytes(data)
        path.chmod(0o755)
        process = start_traced(path)
        begun, passed = False, 0
        while True:
            _, status = os.waitpid(process, 0)
            if not os.WIFSTOPPED(status):
                raise SystemExit("the program ended before main (status %#x)" % status)
            signal_number = os.WSTOPSIG(status)
            if signal_number != signal.SIGTRAP:
                passed = signal_number      # the program's own: it gets it
            else:
                with open("/proc/%d/mem" % process, "rb+", 0) as memory:
                    if begun and read_at(memory, self.main, 1) == BREAKPOINT:
                        found = [(start, read_at(memory, start, size)) for start, size in self.places]
                        os.kill(process, signal.SIGKILL)
                        os.waitpid(process, 0)
                        return found
                    # Each exec replaces the image and removes the breakpoint.
                    # Install it again if the port restarts before main.
                    memory.seek(self.main)
                    memory.write(BREAKPOINT)
                begun, passed = True, 0
            LIBC.ptrace(CONTINUE, process, None, ctypes.c_void_p(passed))

    def differ(self, one, other):
        """Returns the names of variables whose bytes differ between two runs.
        Assigns each changed byte to the last variable starting at or below its address,
        or to the first variable if none starts that low."""
        names = set()
        for (start, a), (_, b) in zip(one, other):
            for i in range(0, len(a), 4096):
                if a[i:i + 4096] != b[i:i + 4096]:
                    names |= {self.variables[max(bisect.bisect_right(self.starts, start + j) - 1, 0)][1]
                              for j in range(i, min(i + 4096, len(a))) if a[j] != b[j]}
        return names


def compare(path, folder, game, what):
    """Runs the program with the selected constructors in original, reversed and shuffled order.
    Returns the names of variables that differ at main after filtering out host changes,
    along with the number of selected constructors."""
    program = Program(str(path), game)
    count = len(program.slots)
    mixed = list(range(count))
    random.Random(1).shuffle(mixed)
    copy, found = Path(folder) / "program", set()
    own = program.run(copy, range(count))
    for name, turn in (("the other way round", range(count - 1, -1, -1)), ("mixed", mixed)):
        names = program.differ(own, program.run(copy, turn))
        # Ignore names beginning with port_ or _port_ and the C++ library's exception pool.
        host = {n for n in names if re.match(r"_?port_|_ZN12_GLOBAL__N_114emergency_poolE$", n)}
        print("%s: %d files' start-up code %s: %d of the game's variables differ%s" % (
            what, count, name, len(names - host), ", %d of the host's" % len(host) if host else ""))
        found |= names - host
    for name in sorted(found)[:20]:
        print("    " + name)
    return found, count


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--tag", required=True, help="the folder under build/port whose program to run")
    path = ROOT / "build" / "port" / parser.parse_args().tag / "image-run.elf"
    if not path.exists():
        print("no program at %s: link one first (port/link.py --compiler clang --tag TAG)" % path)
        return 2
    with tempfile.TemporaryDirectory() as folder:
        for name, text in SMALL.items():
            (Path(folder) / (name + ".cpp")).write_text(text)
        small = Path(folder) / "small"
        subprocess.run(["clang", "-m32", "-O0", "-no-pie", "-o", small] + [Path(folder) / (n + ".cpp") for n in SMALL],
                       check=True)
        found, _ = compare(small, folder, "_GLOBAL__sub_I_", "a small program with a need")
        if "first" not in found:
            print("FAIL: the small program's need was not found")
            return 1
        found, count = compare(path, folder, "_GLOBAL__sub_I_", "the game")
    good = not found and count > 1
    print("%s: the order of the files' start-up code %s" % (("ok", "does not matter") if good else ("FAIL", "matters")))
    return 0 if good else 1


if __name__ == "__main__":
    sys.exit(main())
