#!/usr/bin/env python3
"""port/checks/test.py: the tests of port/checks. None needs the game's data and none starts the game.

    python3 port/checks/test.py
    python3 port/checks/test.py --windows       # and the race detector in a Windows program, under Wine

Its parts are the pools under the address checker (pools_test.py), the race detector (races_test.py), the command, the
reports and the list (command_test.py) and the two builds compared (states_test.py). Here are the three that are left:

The thread start. A program that starts a thread, linked as the game is. With the port's own port/link/thread_start.c it ends
at once under the address checker. With this folder's form of that file, host/thread_start.c, it runs.

The faults mended. For each one, the game's own file built with the checker that found it, and the place run with the values
that showed it (faults_test.cpp).

The source's promises. A small program with promises kept and broken (promises_test.cpp), built as a checked game file is: a
report for each broken one, none for the others.

In the code checks is run.py, states is states.py and probe is port/probe.py, each loaded as a module by main.

Prints a line for each check; the exit status is 0 when every one passes. Needs clang with the checkers' 32-bit libraries and
a 32-bit host C library."""

import argparse
import concurrent.futures
import os
import subprocess
import sys

sys.dont_write_bytecode = True
import command_test  # noqa: E402
import pools_test  # noqa: E402
import races_test  # noqa: E402
import states_test  # noqa: E402
from testing import (  # noqa: E402
    CHECKS, HOST_CC, HOST_LINK, OUT, ROOT, check, checked_words, failed, game_command, link_copy, load, must, run)

sys.path.insert(0, str(ROOT / "port"))
import test_settings  # noqa: E402  (port/test_settings.py)


# a fault mended: its number in faults_test.cpp, the checker's word that found it, the kind of
# finding that must not come any more, and what it was
FAULTS = (
    (1, "bool", "bool", "a sound's count of pitch ranges read as a bool (sound_playback.cpp, sound_definition_can_play)"),
)


def test_faults(checks, probe, log):
    """Each mended place from the game's own file, run with the values that showed the fault."""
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
        got = [f["kind"] for f in checks.reports.findings(p.stdout + "\n" + p.stderr)]
        check(p.returncode == 0 and kind not in got, "fault %d: %s: the console's result, and no %s finding" % (
            number, what, kind), "exit %d, found %s" % (p.returncode, got))


def test_promises(checks, probe, log):
    """The promises of the game's source: port/compat/msvc.h's form of __assume in a checked program, and the reports of
    promises.c, with a checker's library in the program and without one."""
    broken = [("promises", "promise_pointer"), ("promises", "promise_case"), ("promises", "s_promise_test::promise_member")]
    for form, words, what in (("with_checker", ["null", "promises"], "with the undefined-behaviour checker"),
                              ("alone", ["promises"], "alone")):
        found = checks.settings(undefined=words)
        driver, _, game_words = checked_words(found)
        stem = OUT / ("promises_" + form)
        obj, own = stem.with_suffix(".o"), stem.with_name(stem.name + "_own.o")
        must(game_command(probe) + driver + game_words + ["-c", "-o", obj, CHECKS / "promises_test.cpp"], log)
        must(HOST_CC + driver + ["-DPORT_CHECKS_PROMISES", "-c", "-o", own, CHECKS / "promises.c"], log)
        must(HOST_LINK + driver + ["-o", stem, link_copy(obj, log), own], log)
        for old in OUT.glob(stem.name + "_log.*"):
            old.unlink()
        p = run([stem], log, env={"UBSAN_OPTIONS": "print_stacktrace=1:log_path=%s_log" % stem}, timeout=60)
        text = "\n".join(f.read_text() for f in sorted(OUT.glob(stem.name + "_log.*")))
        got = checks.reports.findings(text)
        names = [(f["kind"], f["function"]) for f in got]
        # (without the checker's library a report has the name that the source gives, which has no class: promises.c)
        want = broken if form == "with_checker" else [(k, n.split("::")[-1]) for k, n in broken]
        check(p.returncode == 0 and names == want and all(f["count"] == 1 for f in got),
              "promises, %s: each broken promise of the source is one report, and the program goes on" % what,
              "exit %d, %s" % (p.returncode, names))
        check(p.stdout.split("\n")[0] == "kept" and p.stdout.count("reached in promise_case") == 3 and
              p.stdout.count("reached in") == 3,
              "promises, %s: a promise that is kept says nothing, and the runtime still hears of an __assume(0)" % what,
              p.stdout[-300:])
    p = run([OUT / "promises_alone"], log, env={"UBSAN_OPTIONS": "", "ASAN_OPTIONS": ""}, timeout=60)
    check(p.returncode == 0 and len(checks.reports.findings(p.stderr)) == 3,
          "promises: with no file named for them the reports go to the standard error", p.stderr[-300:])


def test_thread(log):
    """A program that starts a thread, with the port's own thread start and with this folder's form of it."""
    results = {}
    for owner, source in (("port", ROOT / "port" / "link" / "thread_start.c"),
                          ("folder", CHECKS / "host" / "thread_start.c")):
        stem = OUT / ("thread_" + owner)
        must(HOST_CC + ["-fsanitize=address", "-c", "-o", str(stem) + "_start.o", source], log)
        must(HOST_CC + ["-fsanitize=address", "-c", "-o", str(stem) + "_main.o", CHECKS / "thread_test.c"], log)
        must(HOST_LINK + ["-fsanitize=address", "-Wl,--wrap=pthread_create",
                          "-Wl,--export-dynamic-symbol=pthread_create", "-o", stem, str(stem) + "_start.o",
                          str(stem) + "_main.o"], log)
        p = run([stem], log, env={"ASAN_OPTIONS": "detect_leaks=0"}, timeout=60)
        results[owner] = (p.returncode, p.stdout + p.stderr)
    code, text = results["port"]
    check(code != 0 and "already joined thread" in text, "thread start: the port's own file under the address checker "
          "ends the program at its first thread", "exit %d: %s" % (code, text[-200:]))
    code, text = results["folder"]
    check(code == 0 and "thread: 42" in text, "thread start: with this folder's form the thread runs and is joined",
          "exit %d: %s" % (code, text[-200:]))


def rows_of_parts(checks, states, probe, log):
    """The parts, each with what it needs, in rows that are run side by side. Parts that write the same files are in one
    row."""
    reports, compare, windows = checks.reports, states.states_compare, states.states_windows
    return (
        [(pools_test.test_pools, checks, probe, log)],
        [(test_thread, log), (command_test.test_other_command, log)],
        [(races_test.test_races, checks, reports, log), (races_test.test_at_once, checks, reports, log),
         (races_test.test_between, checks, reports, log), (races_test.test_each_instruction, checks, reports, log),
         (races_test.test_ending, checks, reports, log), (races_test.test_no_room, checks, reports, log)],
        [(races_test.test_races_command, "in-order", (), log)],
        [(races_test.test_races_command, "racing", (*races_test.RACES, races_test.RACES_IN_LIBRARY), log)],
        [(races_test.test_races_refused, log)],
        [(races_test.test_entries, checks, log), (races_test.test_waits_followed, checks),
         (races_test.test_windows_waits_followed, checks), (races_test.test_left_out, checks)],
        [(test_faults, checks, probe, log), (test_promises, checks, probe, log)],
        [(command_test.test_names, checks, states), (command_test.test_checkers, checks),
         (command_test.test_reports, reports), (command_test.test_function_names, reports), (command_test.test_list, reports),
         (command_test.test_open_places, reports), (command_test.test_table, reports), (command_test.test_known, reports)],
        [(command_test.test_minimal, checks, reports, log), (command_test.test_menus, checks, log),
         (command_test.test_menus_image,), (command_test.test_menus_ended, log), (command_test.test_menus_nobody_checked, log),
         (command_test.test_menus_without_room, checks, log), (command_test.test_other_command_without_room, checks, log),
         (command_test.test_drawing_threads, checks), (command_test.test_drawing_threads_elsewhere, checks, windows, log)],
        [(states_test.test_compared, compare), (states_test.test_levels, compare), (states_test.test_fields, compare),
         (states_test.test_wrapped, states), (states_test.test_menus, states), (states_test.test_play_told, states),
         (states_test.test_builds, states), (states_test.test_windows, states, windows, log), (states_test.test_play, log),
         (states_test.test_writer, probe, log), (states_test.test_nobody_checked, states, log),
         (command_test.test_ended_early, checks, log), (states_test.test_ended_early, states, log)])


def in_turn(row):
    for part, *needs in row:
        part(*needs)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--windows", action="store_true", help="also the race detector's program as a Windows one, under Wine in "
                    "port/winplay's prefix")
    args = ap.parse_args()
    os.chdir(ROOT)
    OUT.mkdir(parents=True, exist_ok=True)
    test_settings.own(OUT / "root")
    checks = load("port_checks_run", CHECKS / "run.py")
    states = load("port_checks_states", CHECKS / "states.py")
    probe = load("port_checks_probe", ROOT / "port" / "probe.py")
    with open(OUT / "test.log", "w") as log, concurrent.futures.ThreadPoolExecutor() as side_by_side:
        parts = [*rows_of_parts(checks, states, probe, log)]
        if args.windows:
            parts.append([(races_test.test_races_windows, checks, checks.reports, library, log)
                          for library in ("msvcrt", "ucrtbase")])
        rows = [side_by_side.submit(in_turn, row) for row in parts]
        for row in rows:
            try:
                row.result()
            except (OSError, RuntimeError, subprocess.TimeoutExpired) as error:
                check(False, "the tests could be built and run", str(error))
    print("%d checks failed" % len(failed) if failed else "all checks passed")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
