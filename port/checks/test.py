#!/usr/bin/env python3
"""port/checks/test.py: the tests of port/checks. None needs the game's data
and none starts the game.

    python3 port/checks/test.py

The pools. A small program is made of the game's own pool code
(src/record_pool.cpp) and its calls round a load (src/game_state_modules.cpp),
built as port/checks/run.py builds the game's files, with checks.c in front
of the pool functions as in the game's link. Each case of pools_test.cpp does
one thing with a record or with a block, and the test reads what the checkers
said: a finding where one is due, of the kind and in the function that are
due, and none where the game does nothing wrong.

The thread start. A program that starts a thread, linked with the port's
thread start as the game is: it ends at once under the address checker, and
runs with this folder's form of that file.

The command. What run.py gives the compiler for each choice of checkers,
how it reads the checkers' reports and how it sorts them against the list;
and the list itself: each row names a function that is in the file it names.
So does each name by which the linker puts a function of this folder in front
of one of the game's.

The two builds compared. states.py's comparison of two runs' lines and of two
whole states, on made-up ones, what it gives the two builds, and the gamepads
that play and the second random seed, both by the tick (states_play_test.cpp).

The source's promises. A small program with promises kept and broken
(promises_test.cpp), built as a checked game file is: a report for each broken
one, none for the others.

The checker of a Windows program. A small program with one fault of each kind,
built with undefined.c as states.py --checked --windows builds the game: a line
for each place once, and the function its map has there.

The faults mended. For each one, the game's own file built with the checker
that found it, and the place run with the values that showed it
(faults_test.cpp).

Prints a line for each check; the exit status is 0 when every one passes.
Needs clang with the checkers' 32-bit libraries and a 32-bit host C library."""

import argparse
import concurrent.futures
import importlib.util
import os
import re
import shutil
import struct
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
CHECKS = ROOT / "port" / "checks"
OUT = ROOT / "build" / "checks" / "test"
SIDE_BY_SIDE = 6            # compilers and cases of the pools' program at once
sys.dont_write_bytecode = True
sys.path.insert(0, str(ROOT / "port"))
import test_settings  # noqa: E402  (port/test_settings.py)

# the command port/link.py gives this folder's C files, and the link of its Linux programs
HOST_CC = ["clang", "--target=i686-linux-gnu", "-std=c99", "-O1", "-w", "-mstackrealign", "-Iport/platform", "-msse2",
           "-mfpmath=sse", "-fno-pic"]
HOST_LINK = ["clang++", "--target=i686-linux-gnu", "-fuse-ld=bfd", "-no-pie", "-pthread"]
POOL_SETTING = "HALO2_PORT_CHECKS_POOLS"
CACHE_SETTING = "HALO2_PORT_CHECKS_CACHES"
HEAP_SETTING = "HALO2_PORT_CHECKS_HEAPS"
LEVEL_SETTING = "HALO2_PORT_CHECKS_LEVEL"

# a case of pools_test.cpp: the finding that is due (its kind and the function
# it is in) or None, and what the case shows
POOL_CASES = (
    ("none", None, "a pool made and three records taken"),
    ("free", ("use-after-poison", "port_checks_test_read"), "a read of a record that was given back"),
    ("salt", None, "a free record's first bytes, which every walk of a pool reads"),
    ("again", None, "a record given back, handed out again and filled whole"),
    ("past", ("use-after-poison", "port_checks_test_fill"), "a write past a record's end into a free one"),
    ("save", None, "the game's save of its whole state, free records too"),
    ("saved", ("use-after-poison", "port_checks_test_read"), "a free record read after a save"),
    ("written", None, "the game's other two writes of its whole state, to a saved game and for a player who joins"),
    ("keep", ("use-after-poison", "port_checks_test_keep"), "the same copy of the whole state past the game's save"),
    ("nested", ("use-after-poison", "port_checks_test_read"), "a save with a load inside it: nothing until its end, "
     "then a free record read"),
    ("load", None, "a record that the state loaded holds in use"),
    ("loaded", ("use-after-poison", "port_checks_test_read"), "a record that the state loaded holds free"),
    ("all", ("use-after-poison", "port_checks_test_read"), "a record read after the pool was emptied"),
    ("off", None, "a free record read with the pools left unmarked (%s=0)" % POOL_SETTING),
    ("other", None, "a free record of a pool outside the game's state"),
    ("unnamed", None, "a free record when the game has not taken the state's memory"),
    ("pages", ("use-after-poison", "port_checks_test_read"), "a free record of a pool in a block of the game's page "
     "allocator"),
    ("pages-state", None, "the same with the game state's pools alone marked (%s=state)" % POOL_SETTING,
     {POOL_SETTING: "state"}),
    ("pages-disposed", None, "a pool given up by the game's own call, and its block taken again and filled"),
    ("pages-freed", None, "a pool whose block is given back with no word of the pool, taken again and filled"),
    ("console", ("use-after-poison", "port_checks_test_read"), "a free record of a pool over the console's memory"),
    ("console-handed", None, "the same memory filled by its next owner"),
    ("cache", None, "an entry of a page cache, filled in the bytes its owner asked for"),
    ("cache-sector", None, "the same filled to the end of its last 512 bytes, as the game reads an entry from a file"),
    ("cache-past", ("use-after-poison", "port_checks_test_read"),
     "a read of the byte behind a cache entry's last 512 bytes"),
    ("cache-pages", None, "the same with a block's pages opened whole (%s=pages)" % CACHE_SETTING,
     {CACHE_SETTING: "pages"}),
    ("cache-free", ("use-after-poison", "port_checks_test_read"), "a read of a cache's page that no block has"),
    ("cache-off", None, "the same with the caches left unmarked (%s=0)" % CACHE_SETTING, {CACHE_SETTING: "0"}),
    ("cache-deleted", ("use-after-poison", "port_checks_test_read"), "a read of a cache entry that was thrown out"),
    ("cache-flushed", ("use-after-poison", "port_checks_test_read"), "a read of an entry after the cache was emptied"),
    ("cache-again", None, "an entry thrown out and its pages taken by a longer one, filled whole"),
    ("cache-given-up", None, "a cache's memory given up and filled by its next owner"),
    ("cache-handed", None, "a cache's memory handed to a new owner with no word from the cache"),
    ("font", None, "an entry of the font's pixels, filled"),
    ("font-past", ("use-after-poison", "port_checks_test_read"), "a read behind it, in its last page of 16 bytes"),
    ("font-deleted", ("use-after-poison", "port_checks_test_read"), "a read of it after it was thrown out"),
    ("decal", None, "an entry of the decals' vertices, in the game state, filled"),
    ("decal-past", ("use-after-poison", "port_checks_test_read"), "a read behind it, in its last page of 64 bytes"),
    ("decal-saved", ("use-after-poison", "port_checks_test_read"), "a save of the whole state, then a page of the "
     "decals' that no entry has read"),
    ("decal-deleted", ("use-after-poison", "port_checks_test_read"), "a read of a decal's entry after it was thrown out"),
    ("heap-past", ("use-after-poison", "port_checks_test_read"), "a read past a block of the interface's heap"),
    ("heap-next", ("use-after-poison", "port_checks_test_read"), "the same for a block that ends where its neighbour's "
     "header begins"),
    ("heap-off", None, "the same with the heaps left unmarked (%s=0)" % HEAP_SETTING, {HEAP_SETTING: "0"}),
    ("heap-freed", ("use-after-poison", "port_checks_test_read"), "a read of a block of the heap that was given back"),
    ("heap-again", None, "a block given back, its place taken by another, and one made longer in its place"),
    ("heap-moved", ("use-after-poison", "port_checks_test_read"), "a block made longer moves, and its old place is read"),
    ("heap-message", None, "a message's block, given back by the message's own file"),
    ("heap-message-freed", ("use-after-poison", "port_checks_test_read"), "the same block read afterwards"),
    ("heap-handed", None, "a heap's memory handed to a new owner with no word from the heap"),
    ("object", None, "an object given back, the others' blocks moved together, the whole state saved"),
    ("object-freed", ("use-after-poison", "port_checks_test_read"), "an object read after it was given back"),
    ("object-saved", ("use-after-poison", "port_checks_test_read"), "the same after a save of the whole state"),
    ("level", None, "a level's three parts read, a structure changed for a smaller one, the next owner's fill"),
    ("level-behind", ("use-after-poison", "port_checks_test_read"), "a read behind the structure that is loaded"),
    ("level-end", ("use-after-poison", "port_checks_test_read"), "a read behind a level's own data"),
    ("level-left", ("use-after-poison", "port_checks_test_read"), "what a smaller structure leaves of the one before it"),
    ("level-off", None, "the same with the level's data left unmarked (%s=0)" % LEVEL_SETTING, {LEVEL_SETTING: "0"}),
    ("level-structure", ("use-after-poison", "port_checks_test_read"), "a structure read after it was given up"),
    ("level-gone", ("use-after-poison", "port_checks_test_read"), "a level's data read after the level was given up"),
    ("heap", ("heap-buffer-overflow", "port_checks_test_read"), "a read past a block of the host's allocator"),
    ("freed", ("heap-use-after-free", "port_checks_test_read"), "a read of a block that was freed"),
    ("returned", ("stack-use-after-return", "port_checks_test_read"), "a read of a variable of a function that returned"),
    ("stack", ("stack-buffer-overflow", "port_checks_test_stack"), "a read past a variable on the stack"),
    ("shift", ("shift", "port_checks_test_shift"), "a shift by more than the type's width"),
    ("bounds", ("bounds", "port_checks_test_index"), "an index past the end of an array"),
    ("overflow", ("overflow", "port_checks_test_sum"), "a signed sum that does not fit"),
    ("divide", ("divide", "port_checks_test_quotient"), "a division by zero"),
    ("bool", ("bool", "port_checks_test_bool"), "a bool that holds 2"),
    ("float", ("float", "port_checks_test_whole"), "a float too large for a whole number"),
    ("null", ("null", "port_checks_test_member"), "a member function called on a null pointer"),
)
# the cases whose program cannot go on after the report: the processor's own fault follows
NO_RESULT = ("divide",)

failed = []


def check(ok, what, detail=""):
    print("%s  %s%s" % ("ok  " if ok else "FAIL", what, "" if ok or not detail else ": " + detail))
    if not ok:
        failed.append(what)
    return ok


def load(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def run(command, log, env=None, timeout=300):
    args = [str(c) for c in command]
    p = subprocess.run(args, cwd=ROOT, capture_output=True, text=True, errors="replace", timeout=timeout,
                       env=dict(os.environ, **(env or {})))
    log.write(" ".join(args) + "\n" + p.stdout + p.stderr + "\n")
    return p


def must(command, log, env=None):
    p = run(command, log, env)
    if p.returncode:
        raise RuntimeError("%s: exit %d\n%s" % (" ".join(str(c) for c in command[:3]), p.returncode,
                                                (p.stdout + p.stderr)[-2000:]))
    return p.stdout


def game_command(probe):
    """The compiler's command for a game file, as port/probe.py has it for the Linux build."""
    args = argparse.Namespace(compiler="clang", cc="fastcall", std="gnu++11", target="msvc-elf",
                              compat=str(ROOT / "port" / "compat"), platform=str(ROOT / "port" / "platform"),
                              host_dirs=[], game_build=True)
    cmd = probe.command(args, "-", OUT)
    return [c for c in cmd[:-1] if c != "-fsyntax-only"] + ["-I" + str(ROOT / "src")]


def checked_words(found):
    """run.py's settings as the words they come to: the driver's for every
    compiler call, those of them the link alone reads, and the game files' own."""
    words = [w[1:] for w in (found["override"] or "#").split()[1:]]
    game, args, i = [], found["link_args"], 0
    while i < len(args):
        if args[i] == "--game-opt":
            game.append("-O" + args[i + 1])
            i += 1
        elif args[i].startswith("--flag="):
            game.append(args[i][len("--flag="):])
        elif args[i] == "--define":
            game.append("-D" + args[i + 1])
            i += 1
        elif args[i] == "--source":
            i += 1
        i += 1
    return [w for w in words if not w.startswith("-Wl,")], [w for w in words if w.startswith("-Wl,")], game


def link_copy(obj, log):
    """An object as port/link.py's copies are: every at sign of a name a tilde
    (the linker keeps the at sign for versions of a name)."""
    names = {line.split()[-1] for line in must(["nm", obj], log).splitlines() if line.split()}
    table = obj.with_suffix(".names")
    table.write_text("".join("%s %s\n" % (n, n.replace("@", "~")) for n in sorted(names) if "@" in n))
    copy = obj.with_name("link_" + obj.name)
    must(["objcopy", "--redefine-syms=" + str(table), obj, copy], log)
    return copy


def pools_program(found, probe, log, side_by_side):
    """The program of the pool cases: the game's own files with checks.c in front of their functions."""
    driver, link_words, game_words = checked_words(found)
    game, host = game_command(probe) + driver + game_words, HOST_CC + driver
    of_the_game = ("record_pool", "record_pool_dispose", "physical_memory", "physical_memory_candidates",
                   "game_state_modules", "loop_allocator")
    # the compiler layer's own functions too: the page manager's file asks for the stack probe
    compiled = [(game, CHECKS / "pools_test.cpp"), (game, CHECKS / "pools_test_state.cpp")]
    compiled += [(game, ROOT / "src" / (name + ".cpp")) for name in of_the_game]
    compiled += [(host, CHECKS / "checks.c"), (host, CHECKS / "pools_test_host.c")]

    def make(step):
        command, source = step
        obj = OUT / (source.stem + ".o")
        must(command + ["-c", "-o", obj, source], log)
        return link_copy(obj, log)
    program = OUT / "pools_test"
    must(HOST_LINK + driver + link_words + ["-o", program] + list(side_by_side.map(make, compiled)), log)
    return program


def check_pool_case(checks, case, p):
    """What a run of the program said of one case, against what is due."""
    name, due, what = case[:3]
    got = [(f["kind"], f["function"]) for f in checks.findings(p.stdout + "\n" + p.stderr)]
    went_on = ("case %s:" % name) in p.stdout
    if due is None:
        check(not got and went_on and p.returncode == 0, "pools: %s: no finding" % what,
              "found %s, exit %d" % (got, p.returncode))
    else:
        check(due in got and (went_on or name in NO_RESULT), "pools: %s: %s in %s%s" % (
            what, due[0], due[1], "" if name in NO_RESULT else ", and the program goes on"),
            "found %s, exit %d" % (got, p.returncode))


def test_pools(checks, probe, log):
    found = checks.settings(address=True, undefined=[w for w in checks.UNDEFINED_DEFAULT if w != "promises"])
    wraps = [w for w in checked_words(found)[1] if w.startswith("-Wl,--wrap=")]
    check(len(wraps) == len(checks.pool_names()) >= 32, "the link puts checks.c in front of %d of the game's functions"
          % len(wraps))
    with concurrent.futures.ThreadPoolExecutor(SIDE_BY_SIDE) as side_by_side:
        program = pools_program(found, probe, log, side_by_side)

        def play(case):
            setting = case[3] if len(case) > 3 else {POOL_SETTING: "0"} if case[0] == "off" else None
            return run([program, case[0]], log, env=setting, timeout=120)
        for case, p in zip(POOL_CASES, side_by_side.map(play, POOL_CASES)):
            check_pool_case(checks, case, p)
    # with no checker the file is nothing: no name of its own in a plain link
    plain = OUT / "checks_plain.o"
    must(HOST_CC + ["-c", "-o", plain, CHECKS / "checks.c"], log)
    names = [line for line in must(["nm", "--defined-only", "-g", plain], log).splitlines() if line.strip()]
    check(not names, "checks.c built with no checker defines no name", ", ".join(names))


# a fault mended: its number in faults_test.cpp, the checker's word that found it, the kind of
# finding that must not come any more, and what it was
FAULTS = (
    (1, "bool", "bool", "a sound's count of pitch ranges read as a bool (src/sound_playback.cpp, sound_definition_can_play)"),
)


def test_faults(checks, probe, log):
    for number, word, kind, what in FAULTS:
        found = checks.settings(undefined=[word])
        driver, _, game_words = checked_words(found)
        obj = OUT / ("fault_%d.o" % number)
        must(game_command(probe) + driver + game_words + ["-DPORT_CHECKS_FAULT=%d" % number, "-c", "-o", obj,
                                                          CHECKS / "faults_test.cpp"], log)
        program = OUT / ("fault_%d" % number)
        # the game's functions the place does not call are left without an address
        must(HOST_LINK + driver + ["-Wl,--unresolved-symbols=ignore-all", "-o", program, link_copy(obj, log)], log)
        p = run([program], log, timeout=60)
        got = [f["kind"] for f in checks.findings(p.stdout + "\n" + p.stderr)]
        check(p.returncode == 0 and kind not in got, "fault %d: %s: the console's result, and no %s finding" % (
            number, what, kind), "exit %d, found %s" % (p.returncode, got))


def test_promises(checks, probe, log):
    """The promises of the game's source: port/compat/msvc.h's form of __assume in a checked program, and the reports of
    promises.c, with a checker's library in the program and without one."""
    broken = [("promises", "promise_pointer"), ("promises", "promise_case"), ("promises", "s_promise_test::promise_member")]
    for words, what in ((["null", "promises"], "with the undefined-behaviour checker"), (["promises"], "alone")):
        found = checks.settings(undefined=words)
        driver, _, game_words = checked_words(found)
        stem = OUT / ("promises_%d" % len(words))
        obj, own = stem.with_suffix(".o"), stem.with_name(stem.name + "_own.o")
        must(game_command(probe) + driver + game_words + ["-c", "-o", obj, CHECKS / "promises_test.cpp"], log)
        must(HOST_CC + driver + ["-DPORT_CHECKS_PROMISES", "-c", "-o", own, CHECKS / "promises.c"], log)
        must(HOST_LINK + driver + ["-o", stem, link_copy(obj, log), own], log)
        for old in OUT.glob(stem.name + "_log.*"):
            old.unlink()
        p = run([stem], log, env={"UBSAN_OPTIONS": "print_stacktrace=1:log_path=%s_log" % stem}, timeout=60)
        text = "\n".join(f.read_text() for f in sorted(OUT.glob(stem.name + "_log.*")))
        got = checks.findings(text)
        names = [(f["kind"], f["function"]) for f in got]
        want = broken if len(words) > 1 else [(k, n.split("::")[-1]) for k, n in broken]
        check(p.returncode == 0 and names == want and all(f["count"] == 1 for f in got),
              "promises, %s: each broken promise of the source is one report, and the program goes on" % what,
              "exit %d, %s" % (p.returncode, names))
        check(p.stdout.split("\n")[0] == "kept" and p.stdout.count("reached in promise_case") == 3 and
              p.stdout.count("reached in") == 3,
              "promises, %s: a promise that is kept says nothing, and the runtime still hears of an __assume(0)" % what,
              p.stdout[-300:])
    p = run([OUT / "promises_1"], log, env={"UBSAN_OPTIONS": "", "ASAN_OPTIONS": ""}, timeout=60)
    check(p.returncode == 0 and len(checks.findings(p.stderr)) == 3,
          "promises: with no file named for them the reports go to the standard error", p.stderr[-300:])


WINDOWS_GAME = """
extern "C" int printed(int);
int __fastcall asked(int x);                    // a function of the game's that the state writer goes in front of
__declspec(noinline) int __fastcall asked(int x) { return x + 1; }
int __fastcall beside(int x) { return asked(x) * 2; }
"""
WINDOWS_CALLER = """
int __fastcall asked(int x);
int __fastcall caller(int x) { return asked(x) * 3; }
"""
WINDOWS_BEFORE = """
int __fastcall real_asked(int x) __asm__("__real_?asked@@YIHH@Z");
int __fastcall our_asked(int x) __asm__("__wrap_?asked@@YIHH@Z");
int __fastcall our_asked(int x) { return real_asked(x) + 100; }
"""


def states_options(**given):
    """What states.py's command line comes to, with these options given."""
    options = dict(tag="states", jobs=6, data=None, xbe=None, game_opt="2", flag=[], play=0, levels=0, map=0,
                   difficulty=None, rounded=False, windows=False, split_screen=False, checked=False)
    return argparse.Namespace(**dict(options, **given))


def both_builds(states, **given):
    """The commands that play the usual build and the other one, with these options given."""
    return [states.run_command(states_options(**given), "first", other, [])[0] for other in (False, True)]


def following(command, option):
    """The word behind an option of a command."""
    return command[command.index(option) + 1]


def test_windows(states, log):
    """What --windows does to the Windows program's objects, on three small ones; and the run it asks for."""
    folder = OUT / "windows"
    shutil.rmtree(folder, ignore_errors=True)
    folder.mkdir()
    name = "?asked@@YIHH@Z"
    for stem, text in (("game", WINDOWS_GAME), ("caller", WINDOWS_CALLER), ("before", WINDOWS_BEFORE)):
        (folder / (stem + ".cpp")).write_text(text)
        must(["clang++", "--target=i686-pc-windows-msvc", "-O2", "-c", "-o", folder / (stem + ".obj"), folder / (stem + ".cpp")], log)
    (folder / "changed").mkdir()
    objects = [str(folder / "game.obj"), str(folder / "caller.obj")]
    swap = states.in_front(objects, str(folder / "before.obj"), folder / "changed", (name,))

    def names(obj):
        return {l.split()[-1]: l.split()[-2] for l in states.said([states.llvm("llvm-nm"), obj]).splitlines() if l.strip()}
    game, before, caller = (names(o) for o in (swap[objects[0]], folder / "before.obj", objects[1]))
    check(list(swap) == objects[:1] and game.get("__real_" + name) == "T" and name not in game and before.get(name) == "T" and
          before.get("__real_" + name) == "U" and caller.get(name) == "U",
          "states: in a Windows program the state writer's function stands in front of the game's, whose own file still calls "
          "its own", "%s %s %s" % (game, before, caller))
    try:
        states.in_front(objects[1:], str(folder / "before.obj"), folder / "changed", (name,))
        told = "nothing"
    except ValueError as error:
        told = str(error)
    check(name in told, "states: a function that no object of the Windows program has is named, and nothing is linked", told)
    args = states_options(data="DATA", xbe="XBE", play=3, levels=900, map=801, rounded=True, windows=True)
    linux = states.run_command(args, "first", False, ["--seconds", "9"])[0]
    windows = states.windows_settings(args, "other", states.menus(args), 9, folder)
    settings = [{w for w in cmd if w.startswith("HALO2_PORT_") and "STATES=" not in w}
                for cmd in (linux, ["%s=%s" % w for w in windows.items()])]
    check("HALO2_PORT_CAMPAIGN_PLAYERS=3" in settings[0] and settings[0] <= settings[1] and
          windows["HALO2_PORT_GAMEPAD_SCRIPT"] == "Z:" + following(linux, "--script") and
          windows["HALO2_PORT_CHECKS_STATES"].startswith("Z:/") and windows["HALO2_PORT_WINDOWS_SECONDS"] == "9" and
          windows["HALO2_PORT_DRIVE_Z"] != windows["HALO2_PORT_DRIVE_N"],
          "states: the Windows program plays with the settings of the Linux one, and ends itself", "%s %s" % tuple(settings))
    source = (CHECKS / "host" / "states.cpp").read_text()
    pairs = re.findall(r'STATES_HOST\("(\w+)", "([\w@]+)"\)', source)
    check(len(pairs) == 10 and all(w.startswith("_") for _, w in pairs) and
          len(re.findall(r'__asm__\("(?!__real_|__wrap_)', source)) == 0,
          "states: every function of the host's that states.cpp calls has its Windows name too", str(pairs))


MINIMAL_CASES = """int cases_table[4];
int cases_shift(int by) { return 1 << by; }
int cases_overflow(int more) { return 0x7fffffff + more; }
int cases_bounds(int row) { return cases_table[row]; }
int cases_bool(_Bool *is) { return *is; }
int cases_right(int by) { return (1 << by) + 7 / by + cases_table[by]; }
int main(int count, char **words) {
\tunsigned char two = 2;
\tunsigned sum = cases_right(count);
\tint i;
\tfor (i = 0; i < 3; i++) {
\t\tsum += cases_shift(count + 31);
\t\tsum += cases_overflow(count);
\t\tsum += cases_bounds(count + 4);
\t\tsum += cases_bool((_Bool *)&two);
\t}
\treturn count == 1 ? sum & 0 : words[0][0];
}
"""


def test_other_command(log):
    """run.py --command: a command that builds and runs a small program with a fault, and one without."""
    status = {}
    for name, at in (("right", 3), ("wrong", 4)):
        source, program = OUT / ("other_%s.c" % name), OUT / ("other_%s" % name)
        source.write_text("#include <stdlib.h>\nint main(int count, char **words) { char *block = calloc(4, 1);\n"
                          "\treturn block[%d * count] || !words; }\n" % at)
        build = " ".join(str(w) for w in HOST_CC[:-1] + ["-no-pie", "-o", program, source])
        p = run([sys.executable, CHECKS / "run.py", "--address", "--command", "--name", "test/other-" + name, "--",
                 "sh", "-c", "%s && %s" % (build, program)], log, timeout=60)
        status[name] = (p.returncode, "NEW address heap-buffer-overflow" in p.stdout)
    check(status == {"right": (0, False), "wrong": (1, True)},
          "command: --command finds the fault in a program that another command builds and runs", str(status))


def test_minimal(checks, log):
    """The checker of a Windows program: undefined.c's lines, and run.py's reading of them by the program's map. (The same
    file in a Linux program, whose functions nm lists; the reader gets them in the form of a Windows map. No case divides
    by zero or uses a null pointer: the processor ends the program right behind such a line.)"""
    source, program, lines = OUT / "minimal_cases.c", OUT / "minimal_cases", OUT / "minimal.lines"
    source.write_text(MINIMAL_CASES)
    must(HOST_CC[:-1] + checks.minimal_words() + ["-fno-inline", "-no-pie", "-D" + checks.MINIMAL_DEFINE, "-o", program,
                                                  source, CHECKS / "undefined.c"], log)
    lines.unlink(missing_ok=True)
    p = run([program], log, env=dict(os.environ, HALO2_PORT_CHECKS_REPORTS=str(lines)), timeout=60)
    text = lines.read_text() if lines.exists() else ""
    names = [line.split() for line in run(["nm", program], log).stdout.splitlines()]
    places = OUT / "minimal.map"
    places.write_text(" Address         Publics by Value              Rva+Base               Lib:Object\n" + "".join(
        " 0001:00000000       _%s %016x     %s.obj\n" % (w[2], int(w[0], 16), "damage" if w[2] != "main" else "port__checks__undefined")
        for w in names if len(w) == 3 and w[1] in "Tt"))
    found = checks.minimal_findings(text, checks.map_functions(places))
    got = {(f["kind"], f["function"].lstrip("_"), f["count"]) for f in found}
    check(p.returncode == 0 and got == {("shift", "cases_shift", 1), ("overflow", "cases_overflow", 1),
                                        ("bounds", "cases_bounds", 1), ("bool", "cases_bool", 1)},
          "minimal: each fault is written once with its kind, and the map gives its function; what is right is not", text)
    check({f["file"] for f in found} == {"src/damage.cpp"} and
          {row[2] for row in checks.map_functions(places) if row[1].lstrip("_") == "main"} == {"port/checks/undefined.c"},
          "minimal: the object's name in the map gives the source file, the game's and the port's")


def test_play(log):
    """The gamepads that play by the tick in states.py's runs."""
    program = OUT / "states_play_test"
    must(HOST_CC[:1] + ["-O1", "-Wall", "-Werror", "-o", program, CHECKS / "states_play_test.cpp"], log)
    p = run([program], log, timeout=60)
    seed = [l for l in p.stdout.splitlines() if "second seed" in l]
    lines = [l for l in p.stdout.splitlines() if l not in seed]
    check(len(seed) == 1 and seed[0].startswith("right "),
          "states: the seed that pictures draw from too is a tick's own when the tick begins", "; ".join(seed))
    check(len(lines) == 6 and all(l.startswith("right ") for l in lines),
          "states: the gamepads that play hold the same on a tick in every run, press no list open and let go of every button",
          "exit %d, %s" % (p.returncode, "; ".join(l for l in lines if not l.startswith("right "))))


def test_thread(log):
    results = {}
    for form, source in (("the port's own", ROOT / "port" / "link" / "thread_start.c"),
                         ("this folder's", CHECKS / "host" / "thread_start.c")):
        stem = OUT / ("thread_" + form.split()[1].strip("'s"))
        must(HOST_CC + ["-fsanitize=address", "-c", "-o", str(stem) + "_start.o", source], log)
        must(HOST_CC + ["-fsanitize=address", "-c", "-o", str(stem) + "_main.o", CHECKS / "thread_test.c"], log)
        must(HOST_LINK + ["-fsanitize=address", "-Wl,--wrap=pthread_create",
                          "-Wl,--export-dynamic-symbol=pthread_create", "-o", stem, str(stem) + "_start.o",
                          str(stem) + "_main.o"], log)
        p = run([stem], log, env={"ASAN_OPTIONS": "detect_leaks=0"}, timeout=60)
        results[form] = (p.returncode, p.stdout + p.stderr)
    code, text = results["the port's own"]
    check(code != 0 and "already joined thread" in text, "thread start: the port's own file under the address checker "
          "ends the program at its first thread", "exit %d: %s" % (code, text[-200:]))
    code, text = results["this folder's"]
    check(code == 0 and "thread: 42" in text, "thread start: with this folder's form the thread runs and is joined",
          "exit %d: %s" % (code, text[-200:]))


UNDEFINED_REPORT = """src/unknown_000000.cpp:12:9: runtime error: index 9 out of bounds for type 'long[8]'
    #0 0x813f966 in ?function_1000~~YIJJ~Z (/somewhere/image-run.elf+0x813f966) (BuildId: 00)
    #1 0x8140071 in ?update~c_thing~~UAEXXZ (/somewhere/image-run.elf+0x8140071) (BuildId: 00)
    #2 0x8148d16 in main (/somewhere/image-run.elf+0x8148d16) (BuildId: 00)

SUMMARY: UndefinedBehaviorSanitizer: undefined-behavior src/unknown_000000.cpp:12:9
src/unknown_000000.cpp:30:5: runtime error: load of value 255, which is not a valid value for type 'bool'
    #0 0x813f966 in ?function_2000~~YIJJ~Z (/somewhere/image-run.elf+0x813f966) (BuildId: 00)

src/unknown_000000.cpp:31:5: runtime error: load of value 2, which is not a valid value for type 'bool'
    #0 0x813f966 in ?function_2000~~YIJJ~Z (/somewhere/image-run.elf+0x813f966) (BuildId: 00)

src/unknown_000000.cpp:40:5: runtime error: 3e+09 is outside the range of representable values of type 'long'
    #0 0x813f966 in ?function_3000~~YIJM~Z (/somewhere/image-run.elf+0x813f966) (BuildId: 00)

src/unknown_000000.cpp:41:5: runtime error: 1e+20 is outside the range of representable values of type 'long'
    #0 0x813f966 in ?function_3000~~YIJM~Z (/somewhere/image-run.elf+0x813f966) (BuildId: 00)
"""
# values at odd addresses: three places of one game function (a load of a type
# the checker prints with its other name too, a store, a field's address), a
# member call in a second, an address alone in a third, a negative number
# shifted in a fourth, and a load in a file of the port's own
ODD_REPORT = """src/unknown_000000.cpp:50:5: runtime error: load of misaligned address 0x82d946e6 for type 'const dword' (aka 'const unsigned long'), which requires 4 byte alignment
0x82d946e6: note: pointer points here
    #0 0x813f966 in ?function_6000~~YIJJ~Z (/somewhere/image-run.elf+0x813f966) (BuildId: 00)

src/unknown_000000.cpp:51:5: runtime error: store to misaligned address 0x82d946ea for type 'long', which requires 4 byte alignment
    #0 0x813f966 in ?function_6000~~YIJJ~Z (/somewhere/image-run.elf+0x813f966) (BuildId: 00)

src/unknown_000000.cpp:52:5: runtime error: member access within misaligned address 0x82d94666 for type 's_thing', which requires 4 byte alignment
    #0 0x813f966 in ?function_6000~~YIJJ~Z (/somewhere/image-run.elf+0x813f966) (BuildId: 00)

src/unknown_000000.cpp:60:5: runtime error: member call on misaligned address 0x82d94666 for type 's_thing', which requires 4 byte alignment
    #0 0x813f966 in ?function_6100~~YIJJ~Z (/somewhere/image-run.elf+0x813f966) (BuildId: 00)

src/unknown_000000.cpp:60:5: runtime error: member access within misaligned address 0x82d94666 for type 's_thing', which requires 4 byte alignment
    #0 0x813f966 in ?function_6100~~YIJJ~Z (/somewhere/image-run.elf+0x813f966) (BuildId: 00)

src/unknown_000000.cpp:70:5: runtime error: member access within misaligned address 0x82d94666 for type 's_thing', which requires 4 byte alignment
    #0 0x813f966 in ?function_6200~~YIJJ~Z (/somewhere/image-run.elf+0x813f966) (BuildId: 00)

src/unknown_000000.cpp:80:5: runtime error: left shift of negative value -1
    #0 0x813f966 in ?function_6300~~YIJJ~Z (/somewhere/image-run.elf+0x813f966) (BuildId: 00)

port/runtime/files.c:90:5: runtime error: load of misaligned address 0x82d946e6 for type 'long', which requires 4 byte alignment
    #0 0x813f966 in port_test_read (/somewhere/image-run.elf+0x813f966) (BuildId: 00)
"""
ADDRESS_REPORT = """==123==ERROR: AddressSanitizer: use-after-poison on address 0x80a92d18 at pc 0x080f8a43 bp 0xffaa0468 sp 0xffaa0040
READ of size 64 at 0x80a92d18 thread T0
    #0 0x80f8a42 in __asan_memcpy (/somewhere/image-run.elf+0x80f8a42) (BuildId: 00)
    #1 0x8148c3c in ?function_4000~~YIXXZ (/somewhere/image-run.elf+0x8148c3c) (BuildId: 00)
    #2 0x813ff9d in ?function_5000~~YIXXZ (/somewhere/image-run.elf+0x813ff9d) (BuildId: 00)

Address 0x80a92d18 is a wild pointer inside of access range of size 0x00000040.
SUMMARY: AddressSanitizer: use-after-poison (/somewhere/image-run.elf+0x80f8a42) in __asan_memcpy
==123==ERROR: AddressSanitizer: use-after-poison on address 0x80a92d18 at pc 0x080f8a43 bp 0xffaa0468 sp 0xffaa0040
READ of size 64 at 0x80a92d18 thread T0
    #0 0x80f8a42 in __asan_memcpy (/somewhere/image-run.elf+0x80f8a42) (BuildId: 00)
    #1 0x8148c3c in ?function_4000~~YIXXZ (/somewhere/image-run.elf+0x8148c3c) (BuildId: 00)

SUMMARY: AddressSanitizer: use-after-poison (/somewhere/image-run.elf+0x80f8a42) in __asan_memcpy
"""


def test_command(checks):
    none = checks.settings()
    check(none["override"] is None and not none["link_args"] and not none["run"] and none["tag"] == "plain",
          "command: with no checker nothing is given to the compiler, the link or the run")
    address = checks.settings(address=True)
    check("-fsanitize=address" in address["override"] and "--wrap=" in address["override"] and
          "port/link/thread_start.c=port/checks/host/thread_start.c" in address["link_args"] and
          "ASAN_OPTIONS" in address["run"] and "UBSAN_OPTIONS" not in address["run"] and address["tag"] == "ap",
          "command: --address gives the address checker, the pools' names and the thread start's form")
    check("--wrap=" not in checks.settings(address=True, pools=False)["override"],
          "command: --no-pools leaves the pool functions as they are")
    undefined = checks.settings(undefined=checks.undefined_words(""))
    check("address" not in undefined["override"] and "alignment" not in undefined["override"] and
          "array-bounds" in undefined["override"] and "--flag=-fno-wrapv" in undefined["link_args"] and
          "--source" not in undefined["link_args"] and undefined["tag"] == "u",
          "command: --undefined gives its default set, without the address checker's parts")
    check(checks.undefined_words("bounds,alignment") == ["bounds", "alignment"] and
          checks.settings(undefined=["bounds", "alignment"])["tag"] == "u-bounds-alignment",
          "command: --undefined=LIST gives the list")
    promises = checks.settings(undefined=["promises"])
    check(promises["override"] is None and promises["link_args"][-2:] == ["--define", "PORT_CHECKS_PROMISES"] and
          "UBSAN_OPTIONS" in promises["run"] and promises["tag"] == "u-promises" and
          "PORT_CHECKS_PROMISES" in undefined["link_args"] and "None" not in undefined["override"],
          "command: the source's promises are asked by a macro and no option of the compiler's", str(promises))
    command = checks.command_environment(True, ["bounds", "bool"], OUT)
    check(all(word in command["CCC_OVERRIDE_OPTIONS"] for word in ("+-fsanitize=address,array-bounds ", "+-asan-mapping-offset=")) and
          "--wrap=" not in command["CCC_OVERRIDE_OPTIONS"] and "log_path=%s/log" % OUT in command["ASAN_OPTIONS"],
          "command: --command gives another command the checkers, without the pools and the kinds the runtime answers itself")
    try:
        checks.undefined_words("everything")
        refused = False
    except ValueError:
        refused = True
    check(refused, "command: a word --undefined does not know is refused")
    # the reports
    found = checks.findings(UNDEFINED_REPORT + ADDRESS_REPORT)
    rows = [(f["checker"], f["kind"], f["function"], f["count"]) for f in found]
    check(rows == [("undefined", "bounds", "function_1000", 1), ("undefined", "bool", "function_2000", 1),
                   ("undefined", "bool", "function_2000", 1), ("undefined", "float", "function_3000", 1),
                   ("undefined", "float", "function_3000", 1), ("address", "use-after-poison", "function_4000", 2)],
          "reports: each place is one finding, named by the game's function below the checker's own", str(rows))
    check(found[0]["callers"] == ["c_thing::update", "main"] and found[0]["where"] == "src/unknown_000000.cpp:12:9",
          "reports: a finding has its place and its callers", str(found[0]))
    known_file = OUT / "known_test.tsv"
    known_file.write_text("# a comment\n"
                          "undefined\tbounds\tsrc/unknown_000000.cpp\tfunction_1000\tconsole\tthe test's reason\n"
                          "undefined\tbounds\tsrc/another.cpp\tfunction_1000\tconsole\tanother file's function\n"
                          "address\tuse-after-poison\tsrc/unknown_000000.cpp\tfunction_9000\tharmless\tfor nothing\n")
    known = checks.read_known(known_file)
    new, listed, same, unused = checks.sort_findings(found, known)
    check([f["function"] for f, _ in listed] == ["function_1000"] and listed[0][1]["class"] == "console",
          "list: a row holds for its kind in its function of its file")
    check(sorted((f["kind"], f["where"].split(":")[1]) for f, _ in same) == [("float", "40")],
          "list: a float that fits 32 bits is the same on the console by its value",
          str([(f["kind"], f["where"]) for f, _ in same]))
    check(sorted((f["kind"], f["where"].split(":")[1] if ":" in f["where"] else "") for f in new) ==
          [("bool", "30"), ("bool", "31"), ("float", "41"), ("use-after-poison", "")],
          "list: a bool that holds neither 0 nor 1, odd or even, a float past 32 bits and a use of a free record "
          "are new", str([(f["kind"], f["where"]) for f in new]))
    # a place that is known and not mended: listed, named first, and no failure
    known_file.write_text("undefined\tbounds\tsrc/unknown_000000.cpp\tfunction_1000\tconsole\tthe test's reason\n"
                          "undefined\tbool\tsrc/unknown_000000.cpp\tfunction_2000\topen\tcopied, not only tested\n")
    lines, still_new = checks.summary_lines(found, checks.read_known(known_file), 1)
    check("2 of them open" in lines[0] and sum(1 for l in lines if l.startswith("  OPEN undefined bool")) == 2 and
          not any(f["kind"] == "bool" for f in still_new),
          "list: an open place is in the list, and the summary names it before the others", "\n".join(lines[:6]))
    # values at odd addresses and negative numbers shifted: by function, not in the list
    odd = checks.findings(ODD_REPORT)
    table = dict((r["function"], r) for r in checks.table_by_function(odd))
    check(sorted(table) == ["function_6000", "function_6100", "function_6200", "function_6300"],
          "table: the game's functions with a value at an odd address or a negative number shifted, each once",
          str(sorted(table)))
    six = table.get("function_6000", {})
    check((six.get("places"), six.get("value"), six.get("callee"), six.get("address"), six.get("stops")) ==
          (3, 2, 0, 1, "yes") and "const dword (4)" in six.get("types", {}),
          "table: a function that reads or writes a value at an odd address stops a processor that refuses it",
          str(six))
    check(table.get("function_6100", {}).get("stops") == "in the function called" and
          table.get("function_6100", {}).get("callee") == 1 and
          table.get("function_6200", {}).get("stops") == "no" and table.get("function_6300", {}).get("stops") == "no",
          "table: a member call stops in the function called; an address alone and a shift stop nothing",
          str([(k, v.get("stops")) for k, v in sorted(table.items())]))
    odd_new = checks.sort_findings(odd, [])[0]
    check([(f["kind"], f["file"]) for f in odd_new] == [("alignment", "port/runtime/files.c")],
          "table: the same finding in a file of the port's own is sorted as any other, and is new",
          str([(f["kind"], f.get("file")) for f in odd_new]))
    check([(r["file"], r["function"]) for r in unused] == [("src/another.cpp", "function_1000"),
                                                             ("src/unknown_000000.cpp", "function_9000")],
          "list: a row nothing came for, and one for the same name in another file, are told apart")
    for bad, why in (("undefined\tbounds\tsrc/a.cpp\tf\tconsole\n", "a row without its reason"),
                     ("undefined\tbounds\tsrc/a.cpp\tf\tfine\tbecause\n", "a class that is none of the four")):
        known_file.write_text(bad)
        try:
            checks.read_known(known_file)
            refused = False
        except ValueError:
            refused = True
        check(refused, "list: %s is refused" % why)
    # the folder's own list: every row a place that is there
    rows = checks.read_known(checks.KNOWN)
    stale = []
    for row in rows:
        source = ROOT / row["file"]
        name = row["function"].split("::")[-1]
        if not source.is_file() or name not in source.read_text(errors="replace"):
            stale.append("%s %s" % (row["file"], row["function"]))
    check(not stale, "list: each of known.tsv's %d rows names a function that is in its file" % len(rows),
          ", ".join(stale))
    keys = [(r["checker"], r["kind"], r["file"], r["function"]) for r in rows]
    check(len(keys) == len(set(keys)), "list: no place is in known.tsv twice")


def names_gone(names):
    """Which of these names no function of the game's source has. The compiler writes the types a function is given into its
    name, so a type that is renamed gives the function another one."""
    wanted = {}
    for name in names:
        function, owner, rest = re.match(r"\?(\w+)@(?:(\w+)@)?@(.*)", name).groups()
        types = re.findall(r"[TUV]([a-z]\w+)@", rest) + ([owner] if owner else [])
        wanted.setdefault(function, []).append((name, types))
    head = re.compile(r"^[^\s/#][^;{}]*?\b(%s)\([^;{}]*\)[^;{}()]*\{" % "|".join(wanted), re.M)
    for source in (ROOT / "src").glob("*.cpp"):
        for found in head.finditer(source.read_text(errors="replace")):
            words = set(re.findall(r"\w+", found.group(0)))
            wanted[found.group(1)] = [(name, types) for name, types in wanted[found.group(1)] if not words.issuperset(types)]
    return [name for rest in wanted.values() for name, _ in rest]


def test_names(checks, states):
    """The linker says nothing when it is to put a function in front of one that is not there."""
    # (those without a question mark are the console's system calls)
    names = [name for name in list(states.NAMES) + checks.pool_names() if name.startswith("?")]
    wrong = "?main_time_advance_frame@@YIMPAUs_no_such_type@@@Z"
    gone = names_gone(names + [wrong])
    check(gone == [wrong],
          "names: each of the %d functions that states.cpp and checks.c stand in front of is in the game's source" % len(names),
          ", ".join(gone))


def test_states_compared(states):
    """states.py: where two runs part, and what is a run's own. Made-up lines: no game."""
    names = "tick\tseed\tplaces\tprops\n"
    files = {"first": "1\ta\tb\tc\n2\ta\tb\tc\n3\ta\tb\tc\n100001\ta\tb\tc\n100002\ta\tb",
             "again": "1\ta\tb\tc\n2\ta\tb\td\n3\ta\tb\td\n100001\ta\tb\tc\n",
             "other": "1\ta\tb\te\n2\ta\tb\tc\n3\ta\tx\tc\n100001\ta\tx\tc\n100002\ta\tb\tc\n"}
    paths = {}
    for name, text in files.items():
        paths[name] = OUT / ("states-%s.tsv" % name)
        paths[name].write_text(names + text)
    runs = {name: states.read_states(path) for name, path in paths.items()}
    check(sorted(runs["first"][1]) == [1, 2, 3, 100001], "states: a line cut short by the run's end is left out",
          str(sorted(runs["first"][1])))
    lines, own = states.compare(runs["first"], runs["other"], runs["again"])
    check(dict(own) == {"places": 3} and "4 ticks" in lines[0] and "1 differ between the builds alone" in lines[0],
          "states: a table that differs between the builds is named with its first tick, one that differs between "
          "two runs of one build is not", "\n".join(lines))
    check(states.compare(runs["first"], runs["other"])[1] == {"props": 1, "places": 3},
          "states: without a second run of the first build every table that differs is named")
    check(not states.compare(runs["first"], runs["first"], runs["again"])[1], "states: equal runs differ in nothing")
    lit = [(["tick", "seed", "lights"], {t: [str(t), "a", light] for t in (1, 2)}) for light in "bc"]
    lines, own = states.compare(*lit)
    check(not own and "1 of what is only seen and heard differ" in lines[0] and "  seen   lights" in lines,
          "states: a table of what is only seen and heard is named and never the compiler's", "\n".join(lines))


def test_states_levels(states):
    """states.py: the summary's lines for each level. Three levels of two ticks, the second set back to a checkpoint once:
    the other build parts in the second and the third."""
    head = "tick\tmap\tseed\tplaces\n"
    rows = [(1, 301), (2, 301), (100001, 305), (100002, 305), (200002, 305), (300001, 401), (300002, 401)]
    parted = {(200002, "seed"), (100002, "places"), (300001, "places"), (300002, "places")}
    levels = {}
    for name in ("first", "other"):
        path = OUT / ("states-%s.tsv" % name)
        path.write_text(head + "".join("%d\t%d\t%s\t%s\n" % (
            t, m, *("x" if name == "other" and (t, c) in parted else "a" for c in ("seed", "places"))) for t, m in rows))
        levels[name] = states.read_states(path)
    check(states.by_level(levels["first"], levels["other"]) == [
        ("301", 2, None, None), ("305", 3, (3, 1), (2, 1)), ("401", 2, None, (1, 2))],
          "states: each level says how many ticks both runs have and at which of its own ticks they part",
          str(states.by_level(levels["first"], levels["other"])))
    text = "\n".join(states.compare(levels["first"], levels["other"], levels["first"])[0])
    check("level 301: 2 ticks in both builds' runs: the same random seed and objects' places" in text and
          "level 305: 3 ticks in both builds' runs: the random seed from its tick 3, in 1 ticks; the objects' places "
          "from its tick 2, in 1 ticks" in text and
          "two runs part there" not in text, "states: the summary has a line for each level", text)


def test_states_fields(states):
    """states.py: the names of a whole state's fields. A made-up state with one table of four records of 16 bytes, 0x40 bytes
    into it, at an address of its own."""
    base, at, size = 0x82D47000, 0x40, 16
    whole = bytearray(0x200)
    whole[at:at + 5] = b"props"
    for offset, value in ((0x20, 4), (0x24, size), (0x2C, states.MARK), (0x44, base + at + states.HEAD)):
        struct.pack_into("<I", whole, at + offset, value)
    changed = bytearray(whole)
    struct.pack_into("<f", changed, at + states.HEAD + 2 * size + 8, 1.0)
    struct.pack_into("<I", changed, 0x1F4, 7)
    lines = states.fields(bytes(whole), bytes(changed))
    check("2 of the state's 128 words" in lines[0] and
          any("props +0x8, 1 times, first in record 2" in l and "1)" in l for l in lines) and
          any("in no table +0x1f4" in l for l in lines),
          "states: a field that differs is named by its table, its record and its place in it", "\n".join(lines))
    again = bytearray(whole)
    struct.pack_into("<I", again, 0x1F4, 9)
    lines = states.fields(bytes(whole), bytes(changed), bytes(again))
    check("1 of the state's 128 words" in lines[0] and "1 more differ" in lines[0] and
          not any("+0x1f4" in l for l in lines),
          "states: a word that differs between two runs of one build is left out", "\n".join(lines))
    check(states.fields(bytes(whole), bytes(whole)) == ["fields: 0 of the state's 128 words differ, at 0 kinds of place"],
          "states: two equal states differ in no field")


def test_states_wrapped(states):
    """states.py: the functions of states.cpp in front of the game's, in the program compared and in the checked one."""
    _, env = states.run_command(states_options(), "first", False, [])
    source = (CHECKS / "host" / "states.cpp").read_text()
    check(len(states.NAMES) > 15 and all(n.startswith("?") or n == "_GetTickCount@0" for n in states.NAMES) and
          source.count("STATES_OWN_SEED(") - 1 + source.count('"__wrap_?') + 1 == len(states.NAMES) and
          all("--wrap=" + n.replace("@", "~") in env["CCC_OVERRIDE_OPTIONS"] for n in states.NAMES),
          "states: the command has the linker put states.cpp's functions before the game's", " ".join(states.NAMES))
    linked = sorted(f.name for f in CHECKS.iterdir() if f.suffix in (".c", ".cpp") and "_test" not in f.name)
    check(linked == ["checks.c", "promises.c", "undefined.c"] and states.START.endswith("=port/checks/host/states.cpp"),
          "states: states.cpp lies deeper than the files every program is linked from", " ".join(linked))
    several = states_options(play=4, levels=900, split_screen=True)
    cmd, both = states.checked_command(several, [])
    found = states.checks.settings(address=True, undefined=states.checks.UNDEFINED_DEFAULT)
    wrapped = [w for w in both["CCC_OVERRIDE_OPTIONS"].split() if "--wrap=" in w]
    check(both["CCC_OVERRIDE_OPTIONS"].startswith(found["override"]) and len(wrapped) == len(set(wrapped)) and
          len(wrapped) == len(states.NAMES) + len(states.checks.pool_names()) and
          sum(a in ("--source", "--link-arg=--source") for a in cmd) == 2 and "HALO2_PORT_CHECKS_STATES_PLAY=4" in cmd and
          any(w.startswith("ASAN_OPTIONS=") and w.endswith("log_path=%s/log" % states.checked_folder(several)) for w in cmd),
          "states: --checked puts the state writer and both checkers into one program, no function of the game's twice")


def test_states_menus(states):
    """states.py: which presses take the gamepads from the title screen into the play."""
    usual, alone, two = (both_builds(states, play=pads)[0] for pads in range(3))
    steps = [l.split("#")[0].split() for l in Path(following(two, "--script")).read_text().splitlines() if l.split("#")[0].strip()]
    check("--drive" not in two and following(alone, "--script") == "campaign" and "--drive" in usual and
          len(steps) > 9 and all(re.match(r"(?:screen|maybe):0x[0-9a-f]+(?::\d+)?$|\+\d+$", w[0]) for w in steps),
          "states: with --play the menus' presses wait for their screens, and no driver presses beside them")
    ways = {players: states.menus_script(players) for players in (2, 3, 4)}
    signed = {players: re.findall(r"^screen:0x26 +pad (\d) ", way, re.M) for players, way in ways.items()}
    told = {players: [w for w in both_builds(states, play=players)[0] if "CAMPAIGN_PLAYERS" in w] for players in ways}
    check(signed == {2: ["2"], 3: ["2", "3"], 4: ["2", "3", "4"]} and
          told == {2: [], 3: ["HALO2_PORT_CAMPAIGN_PLAYERS=3"], 4: ["HALO2_PORT_CAMPAIGN_PLAYERS=4"]},
          "states: as many players sign in for the campaign as --play says, and the game takes more than two of them only then",
          "%s %s" % (signed, told))
    hardest = Path(following(both_builds(states, play=2, difficulty="legendary")[0], "--script")).read_text()
    chosen = re.findall(r"^screen:0xc(?::4)? +(?:focus 4|tap a-button)", hardest, re.M)
    check(len(chosen) == 2 and "screen:0xc " not in ways[2], "states: --difficulty is chosen in the lobby, and nothing is without it",
          str(chosen))
    cmd = both_builds(states, play=4, levels=900, split_screen=True)[0]
    script = Path(following(cmd, "--script")).read_text()
    rows = [re.findall(r"^screen:%s:(\d+) +tap a-button" % screen, script, re.M) for screen in ("0xce", "0xcf")]
    check([len(set(row)) for row in rows] == [7, 7] and len(re.findall(r"^level mark", script, re.M)) == 7 and
          "HALO2_PORT_CHECKS_STATES_GAMES=7" in cmd and "HALO2_PORT_CHECKS_STATES_LEVEL=900" in cmd and
          not any("STATES_GAMES" in w or "CAMPAIGN_PLAYERS" in w for w in two + [w for w in cmd if "GAMES=7" not in w]),
          "states: --split-screen plays each type of game once, each on another map, and says how many there are", str(rows))
    check(not re.search(r"\b(?:PAD|MAP|TYPE|DIFFICULTY)\b", re.sub("#.*", "", script + ways[4] + hardest)),
          "states: every word in capitals of a menu's part has its number in the script")


def test_states_play(states):
    """states.py: what each play is told, whichever build it is played on."""
    usual = both_builds(states)[0]
    check(not any("STATES_PLAY" in w for w in usual), "states: nothing is pressed in a level unless --play asks for it")
    check(all("HALO2_PORT_CHECKS_STATES_PLAY=2" in cmd for cmd in both_builds(states, play=2)),
          "states: --play gives both builds the same gamepads")
    played = [states.run_command(states_options(play=2), name, name == "other", [])[0] for name, _ in states.RUNS]
    check(len({following(cmd, "--cache") for cmd in played}) == 3 and "--cache states" in " ".join(usual),
          "states: with --play each play has a map cache of its own, which a script's timed presses need")
    lengths = both_builds(states, levels=900)
    check(all("HALO2_PORT_CHECKS_STATES_LEVEL=900" in cmd for cmd in lengths) and not any("STATES_LEVEL" in w for w in usual),
          "states: --levels ends each level after the same ticks in both builds, and no level without it")
    check(all("HALO2_PORT_CHECKS_STATES_MAP=801" in cmd for cmd in both_builds(states, levels=900, map=801)) and
          not any("STATES_MAP" in w for cmd in lengths for w in cmd),
          "states: --map gives one level the ticks in both builds")


def test_states_builds(states):
    """states.py: what the two builds are made with."""
    usual, _ = states.run_command(states_options(), "first", False, ["--seconds", "9"])
    other, _ = states.run_command(states_options(), "other", True, [])
    check("--link-arg=--game-opt" not in usual and "--link-arg=--game-opt" in other and
          following(usual, "--tag") != following(other, "--tag") and usual[-2:] == ["--seconds", "9"],
          "states: the two builds have a folder each, and what is asked for the play comes last")
    check("--link-arg=--flag=-DPORT_PLAIN_FLOATS" in other and "--link-arg=--flag=-DPORT_PLAIN_FLOATS" not in usual and
          states.PLAIN_FLOATS == load("port_compat_float_unit", ROOT / "port" / "compat" / "float_unit.py").PLAIN_FLOATS,
          "states: an optimised build goes without the console's roundings, by the word that float_unit.py knows")
    rounded = both_builds(states, game_opt="1", rounded=True)
    check([following(cmd, "--link-arg=--game-opt") for cmd in rounded] == ["--link-arg=2", "--link-arg=1"] and
          not any("PLAIN_FLOATS" in w for cmd in rounded for w in cmd) and
          len({following(cmd, "--tag") for cmd in rounded + [usual, other]}) == 4,
          "states: with --rounded both builds are optimised and keep the console's roundings, in folders of their own")
    usual, other = both_builds(states, game_opt="0", flag=["-fsomething"])
    check("--link-arg=--flag=-fsomething" in other and "--link-arg=--game-opt" not in other and
          "--link-arg=--flag=-fsomething" not in usual,
          "states: a compiler's option goes to the other build alone, which --game-opt 0 leaves at the usual level")


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.parse_args()
    os.chdir(ROOT)
    OUT.mkdir(parents=True, exist_ok=True)
    test_settings.own(OUT / "root")
    checks = load("port_checks_run", CHECKS / "run.py")
    states = load("port_checks_states", CHECKS / "states.py")
    probe = load("port_checks_probe", ROOT / "port" / "probe.py")
    with open(OUT / "test.log", "w") as log:
        try:
            test_command(checks)
            test_names(checks, states)
            for part in (test_states_compared, test_states_levels, test_states_fields, test_states_wrapped,
                         test_states_menus, test_states_play, test_states_builds):
                part(states)
            test_windows(states, log)
            test_thread(log)
            test_other_command(log)
            test_minimal(checks, log)
            test_play(log)
            test_pools(checks, probe, log)
            test_faults(checks, probe, log)
            test_promises(checks, probe, log)
        except (OSError, RuntimeError, subprocess.TimeoutExpired) as error:
            check(False, "the tests could be built and run", str(error))
    print("%d checks failed" % len(failed) if failed else "all checks passed")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
