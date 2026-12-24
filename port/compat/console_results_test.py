#!/usr/bin/env python3
"""port/compat/console_results_test.py: builds and runs
console_results_test.cpp, places where a source line can give another result
in the port than on the console, each from the game's own file at both build
levels: -O0, as port/link.py builds the game by default, and -O2 with
the flags of the player's build (link.py's --game-opt 2).

    python3 port/compat/console_results_test.py            every part
    python3 port/compat/console_results_test.py 32 35      these parts only

Needs clang with a 32-bit host C library. The game's functions a test does not
call are left without an address, so only the test's own file is compiled.
Prints a line for each check; the exit status is 0 when every one passes."""

import argparse
import importlib.util
import os
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
TESTS = ((1, "the sound driver's fixed point"), (2, "the camera shake"), (3, "random points"),
         (4, "a real too large for its byte"), (5, "an object in no cluster"), (6, "a vector made unit length"),
         (7, "the shared copies of it"), (8, "a new particle's random words"), (9, "a box's corners"),
         (10, "the direction a player faces"), (11, "a direction's angles"),
         (12, "a unit's aim"), (13, "a rigid body's step"), (14, "a player's movement"),
         (15, "a direction from two angles"), (16, "the fog's"), (17, "a projectile's"), (18, "a camera's"),
         (19, "another camera's"), (20, "an angle pair's"), (21, "a player's controls"),
         (23, "a second body's step"), (24, "a third body's step"), (25, "a unit's limits"),
         (26, "the nearest points of two edges"), (27, "a triangle against an edge"),
         (29, "an actor's choice of a squad"), (30, "the root of a sum of products"),
         (31, "a path round an obstacle"), (32, "a script function's result"),
         (33, "a rotation's product"), (34, "a rotation set from a matrix"),
         (35, "a body's speed from its surfaces"), (36, "a power of two"))


# A part's second object, compiled alone: a game file its functions hand their results to (32), the
# library functions it must be seen to call (36).
SECOND = {32: 132, 36: 136}


def load(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def game_command(probe, source, folder):
    """The compiler command port/probe.py uses for a game file, clang for the Linux build."""
    args = argparse.Namespace(compiler="clang", target="msvc-elf", std="gnu++11", cc="fastcall", host_headers=False,
                              host_dirs=[], strip_asm=False, compat="port/compat", platform="port/platform",
                              platform_from=None, game_build=None, no_game_build=False, opt="0", tag="results",
                              objects=False)
    return [c for c in probe.command(args, source, Path(folder)) if c != "-fsyntax-only"]


def main():
    sys.dont_write_bytecode = True
    sys.path.insert(0, str(ROOT / "port"))
    os.chdir(ROOT)
    probe, link = load("probe", "port/probe.py"), load("link", "port/link.py")
    levels = (("-O0", ["-O0"]), ("-O2, the player's", ["-O2"] + link.GAME_OPT_FLAGS["clang"]))
    only = [int(a) for a in sys.argv[1:]]
    tests = [t for t in TESTS if not only or t[0] in only]
    failed = 0
    with tempfile.TemporaryDirectory() as folder:
        for number, what in tests:
            for level, flags in levels:
                stem = "%s/%d%s" % (folder, number, level[1:3])
                objects, builds = [], []
                for part in [number] + ([SECOND[number]] if number in SECOND else []):
                    objects.append("%s-%d.o" % (stem, part))
                    builds.append(game_command(probe, "port/compat/console_results_test.cpp", folder) + flags +
                                  ["-DPORT_RESULT_TEST=%d" % part, "-c", "-o", objects[-1]])
                # The linker cuts a name at its "@", so two classes' functions of one name look like
                # one twice defined; no test calls such a function.
                join = ["clang", "--target=i686-linux-gnu", "-no-pie", "-Wl,--unresolved-symbols=ignore-all",
                        "-Wl,-z,muldefs"] + objects + ["-o", stem, "-lm"]
                for command in builds + [join, [stem]]:
                    p = subprocess.run(command, capture_output=True, text=True, errors="replace")
                    if p.returncode:
                        break
                print("%s, %s: %s" % (what, level, "exit %d" % p.returncode))
                for line in (p.stdout + p.stderr[-2000:]).strip().splitlines():
                    print("    " + line)
                failed += p.returncode != 0
    print("console results: %d of %d runs pass" % (2 * len(tests) - failed, 2 * len(tests)))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
