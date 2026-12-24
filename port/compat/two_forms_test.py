#!/usr/bin/env python3
"""port/compat/two_forms_test.py: does a function of the game compute the same with its own part for the whole game
(#if GAME_BUILD) and without it?

Builds and runs two_forms_test.cpp, which calls each such function from the game's own file on made-up input, with
GAME_BUILD on (as the port is built) and off, both at -O0 and at -O2 with the flags of the player's build, and
compares the numbers. Two things must hold for each:

- with the part, every number is the console's, where that is known;
- the two forms agree where the table below says so, and differ where it says that the port needs the part.

    python3 port/compat/two_forms_test.py

Needs clang with a 32-bit host C library. Prints a line for each; the exit status is 0 when every one passes."""

import array
import concurrent.futures
import importlib.util
import os
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SOURCE = "port/compat/two_forms_test.cpp"
#        number, part, what, whether the two forms agree
PARTS = ((1, "a", "a sound effect's parameter (0x2221d0)", False),
         (2, "a", "the camera shake (0x1546f0)", False),
         (3, "a", "the points of a view's layers (0x28580)", False),
         (4, "a", "a light's view, modes 1 and 2 (0x497a0)", True),
         (4, "b", "a light's view, any other mode (0x497a0)", False),
         (5, "a", "an object to be drawn, but its kind (0x133790)", True),
         (5, "b", "that object's kind (0x133790)", False),
         (6, "a", "a searching actor with a target (0x1bed40)", True),
         (6, "b", "a searching actor with none (0x1bed40)", False),
         (7, "a", "objects in a cluster (0x269870)", True),
         (7, "b", "objects in no cluster (0x269870)", False),
         (8, "a", "a gamepad's sticks (0x217c40)", True),
         (9, "a", "the cosine of an impact (0x378170)", True),
         (10, "a", "the slot a script's behaviour hands on (0x1b2e80)", False))


def load(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def numbers(data):
    """The program's output as {part: [(known, console's, found)]}."""
    words, parts = array.array("I", data), {}
    for i in range(0, len(words), 4):
        parts.setdefault(chr(words[i]), []).append(tuple(words[i + 1:i + 4]))
    return parts


def main():
    sys.dont_write_bytecode = True
    sys.path.insert(0, str(ROOT / "port"))
    os.chdir(ROOT)
    probe, link = load("probe", "port/probe.py"), load("link", "port/link.py")
    blocks = load("blocks", "port/compat/game_build_blocks_test.py")
    levels = (("-O0", ["-O0"]), ("-O2", ["-O2"] + link.GAME_OPT_FLAGS["clang"]))
    failed = total = 0
    with tempfile.TemporaryDirectory() as folder, concurrent.futures.ThreadPoolExecutor(4) as pool:
        base = blocks.game_command(probe, SOURCE, folder)
        runs = {}
        for number in sorted({p[0] for p in PARTS}):
            for level, flags in levels:
                for on in (1, 0):
                    command = base + flags + ["-UGAME_BUILD", "-DGAME_BUILD=%d" % on, "-DPORT_FORM_TEST=%d" % number]
                    runs[number, level, on] = pool.submit(blocks.build_and_run, command,
                                                          "%s/%d%s%d" % (folder, number, level[1:], on), text=False)
        for number, part, what, agree in PARTS:
            for level, _ in levels:
                total += 1
                done = [runs[number, level, on].result() for on in (1, 0)]
                if done[0].returncode or done[1].returncode:
                    failed += 1
                    bad = done[0] if done[0].returncode else done[1]
                    print("FAIL %s, %s: exit %d\n%s" % (what, level, bad.returncode,
                                                        bad.stderr.decode(errors="replace")[-1500:]))
                    continue
                on, off = (numbers(d.stdout).get(part, []) for d in done)
                known = [n for n in on if n[0]]
                wrong = sum(n[1] != n[2] for n in known)
                differ = sum(a[2] != b[2] for a, b in zip(on, off))
                good = bool(on) and len(on) == len(off) and not wrong and (differ == 0) == agree
                failed += not good
                print("%s %s, %s: %d of %d numbers differ without the part%s; with it %s" % (
                    "ok  " if good else "FAIL", what, level, differ, len(on),
                    " (they must not)" if agree else " (so the port needs it)",
                    "%d of %d are the console's" % (len(known) - wrong, len(known)) if known
                    else "the console's are not known"))
    print("two forms: %d of %d pass" % (total - failed, total))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
