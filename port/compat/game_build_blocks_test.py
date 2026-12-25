#!/usr/bin/env python3
"""port/compat/game_build_blocks_test.py: builds and runs
game_build_blocks_test.cpp, places where a newer compiler would do something
else with the game's source than the console's did: the source has a part of
its own for the port there, or msvc.h answers it. Each is built from the game's
own file at both build levels: -O0, as port/link.py builds the game by default,
and -O2 with the flags of the player's build (link.py's --game-opt 2).

    python3 port/compat/game_build_blocks_test.py

Needs clang with a 32-bit host C library. The game's functions a test does not
call are left without an address, so only the test's own file is compiled; a call
of the console's libraries does nothing.
Prints a line for each check; the exit status is 0 when every one passes."""

import concurrent.futures
import importlib.util
import os
import re
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
TESTS = ((1, "the Live player's name"), (2, "the clock's block"), (3, "the empty array's block"),
         (4, "the pair filter's block"), (5, "the slot a script's behaviour hands on"),
         (6, "the network's shutdown"),
         (7, "a damage report's kind"), (8, "a melee hit's kind"), (9, "a melee hit's kind, for other machines"),
         (10, "a unit's aiming mode"), (11, "a light's kind with no case"), (12, "the waits for memory"),
         (13, "the fog of a model in the menus"), (14, "a sound's marker"),
         (15, "a blow's sound"), (16, "a body without its component"),
         (17, "cover without tracking"), (18, "a wedge without a target"), (19, "close approach after losing a target"),
         (20, "the names sent to the browser"), (21, "an empty welded contact"),
         (22, "the weather's inverse root"), (23, "a teleporter's damage category"),
         (24, "conversion to a whole number"), (25, "a wheel's direction"),
         (26, "two weapons with one target"), (27, "a shot with the mouse"),
         (28, "the rounded shapes' destructors"), (29, "inspection without tracking"),
         (30, "stalking without tracking"))
# what a part needs of the port's own code, built for the host
HOST_SOURCES = {12: ["port/runtime/clock_threads.c", "port/compat/msvc_runtime.c"], 13: ["port/compat/msvc_runtime.c"]}


def load(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def game_command(probe, source, folder):
    """The compiler command port/probe.py uses for a game file, clang for the Linux build."""
    args = probe.settings()
    return [c for c in probe.command(args, source, Path(folder)) if c != "-fsyntax-only"]


def rename(path):
    """Writes '~' for each '@' in an object's names: GNU ld reads what follows an '@' as a version, and takes two
    Microsoft names that are alike before it for one."""
    data = bytearray(path.read_bytes())
    table, = struct.unpack_from("<I", data, 32)
    size, count = struct.unpack_from("<HH", data, 46)
    for i in range(count):
        kind, _, _, start, length = struct.unpack_from("<IIIII", data, table + i * size + 4)
        if kind == 3:  # a table of names
            data[start:start + length] = data[start:start + length].replace(b"@", b"~")
    path.write_bytes(data)


def library_calls(stem, host=()):
    """An assembler file with a function that does nothing for each call of the console's libraries the object leaves open
    and no object of HOST has: the number at the end of such a name is the size of the arguments the called function takes
    off the stack."""
    def names(objects, which):
        return subprocess.run(["nm", which] + objects, capture_output=True, text=True).stdout.split()
    there = set(names(list(host), "--defined-only")) if host else set()
    calls = [(name, name.rpartition("~")[2]) for name in names([stem + ".o"], "-u")
             if re.fullmatch(r"_\w+~\d+", name) and name not in there]
    Path(stem + "-calls.s").write_text('.section .note.GNU-stack,"",@progbits\n.text\n' + "".join(
        '.globl "%s"\n"%s": ret $%s\n' % (name, name, size) for name, size in calls))
    return stem + "-calls.s"


def host_objects(sources, stem):
    """Files of the port built for the host, as port/runtime/test.py builds them, their names written as rename() does."""
    out = ["%s-host%d.o" % (stem, i) for i in range(len(sources))]
    for source, name in zip(sources, out):
        subprocess.run(["clang", "--target=i686-linux-gnu", "-std=c99", "-O1", "-mstackrealign", "-msse2", "-mfpmath=sse",
                        "-Iport/platform", "-c", "-o", name, source], check=True)
        rename(Path(name))
    return out


def build_and_run(command, stem, text=True, sources=()):
    """Builds one test at one level, links it for the host, with the port's own SOURCES where it needs some, and runs it;
    the last program run, with its output (as bytes with text=False)."""
    host = host_objects(sources, stem)
    join = ["clang", "--target=i686-linux-gnu", "-no-pie", "-Wl,--unresolved-symbols=ignore-all", stem + ".o",
            stem + "-calls.s"] + host + ["-o", stem, "-lm"]
    for step in (command + ["-c", "-o", stem + ".o"], join, [stem]):
        if step is join:
            rename(Path(stem + ".o"))
            library_calls(stem, host)
        done = subprocess.run(step, capture_output=True, **({"text": True, "errors": "replace"} if text else {}))
        if done.returncode:
            break
    return done


def playlist_name_lifetime(probe, folder):
    """A stack slot can still hold the right letters after its lifetime ends. Check the compiler's
    lifetime marker against the last virtual call, where the widget takes its copy."""
    source = "src/settings_and_options_screens.cpp"
    command = probe.command(probe.settings(plain_floats=True), source, Path(folder))
    command.remove("-fsyntax-only")
    code = subprocess.run(command + ["-O2", "-S", "-emit-llvm", "-o", "-"], text=True, capture_output=True, check=True).stdout
    row = re.search(r"^define [^\n]*bind_item_row@c_playlist_saved_game_file_list.*?^}", code, re.M | re.S).group()
    end = row.index("@llvm.lifetime.end.p0(i64 32,")
    return row.index("matchmaking_hopper_get_name") < row.rindex("call x86_thiscallcc void %") < end


def main(tests=TESTS, source="port/compat/game_build_blocks_test.cpp", number_name="PORT_BLOCK_TEST", title="game build blocks",
         sources=HOST_SOURCES):
    """Also console_data_test.py's, with its own parts and file."""
    sys.dont_write_bytecode = True
    sys.path.insert(0, str(ROOT / "port"))
    os.chdir(ROOT)
    probe, link = load("probe", "port/probe.py"), load("link", "port/link.py")
    levels = (("-O0", ["-O0"]), ("-O2, the player's", ["-O2"] + link.GAME_OPT_FLAGS["clang"]))
    failed = 0
    with tempfile.TemporaryDirectory() as folder, concurrent.futures.ThreadPoolExecutor(4) as pool:
        base = game_command(probe, source, folder)
        def options(number):
            if number_name == "PORT_BLOCK_TEST" and number == 21:
                return ["-ftrivial-auto-var-init=pattern"]
            if number_name == "PORT_BLOCK_TEST" and number in (24, 25):
                return ["-DPORT_X86_IN_C"]
            return []

        runs = [(what, level, pool.submit(build_and_run, base + flags + options(number) + ["-D%s=%d" % (number_name, number)],
                                          "%s/%d%s" % (folder, number, level[1:3]), True, sources.get(number, ())))
                for number, what in tests for level, flags in levels]
        for what, level, run in runs:
            done = run.result()
            print("%s, %s: %s" % (what, level, "exit %d" % done.returncode))
            for line in (done.stdout + done.stderr[-2000:]).strip().splitlines():
                print("    " + line)
            failed += done.returncode != 0
        count = len(runs)
        if tests is TESTS:
            good = playlist_name_lifetime(probe, folder)
            print("the playlist name lives through the copy: %s" % ("ok" if good else "FAIL"))
            failed += not good
            count += 1
    print("%s: %d of %d runs pass" % (title, count - failed, count))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
