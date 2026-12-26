#!/usr/bin/env python3
"""Test that the game refuses a network message that says more than there is room for.

    python3 port/compat/network_limits_test.py                       # all of them
    python3 port/compat/network_limits_test.py join_data             # these alone

A machine in a network game cannot trust what another one sends: a count, a size or an index in a message may lie
past the end of what it stands for. The console's program relies on it in a few places. The port checks there, under
GAME_BUILD, and refuses the message as the game refuses a damaged one.

Each file of port/compat/network_limits calls the game's own function with such a message and with a right one. It
runs as the port is built, where every check has to pass, and without the port's part, where it has to fail: so a
test that would not notice the missing check does not count as passed.

Needs clang with a 32-bit host C library; no game data."""

import concurrent.futures
import sys
import tempfile

import game_tests

FOLDER = "port/compat/network_limits"


def main():
    tests = [test for test in game_tests.tests_in(FOLDER) if not sys.argv[1:] or test.stem in sys.argv[1:]]
    unknown = set(sys.argv[1:]) - {test.stem for test in tests}
    if unknown or not tests:
        sys.exit("no such test: " + ", ".join(sorted(unknown)))
    compiler = game_tests.Compiler()
    failed = total = 0
    with tempfile.TemporaryDirectory() as folder, concurrent.futures.ThreadPoolExecutor(4) as pool:
        runs = [(test, level, on, pool.submit(
            game_tests.build_and_run, compiler, [str(test)] + " ".join(game_tests.words_of(test, "with")).split(),
            flags + ["-UGAME_BUILD", "-DGAME_BUILD=%d" % on],
            "%s/%s%s%d" % (folder, test.stem, level, on)))
            for test in tests for level, flags in compiler.levels.items() for on in (1, 0)]
        for test, level, on, run in runs:
            done = run.result()
            # a compiler or linker that fails says so on the error output; the test itself never writes there
            built = not done.stderr.strip()
            good = built and (done.returncode == 0) == bool(on)
            total += 1
            failed += not good
            print("%s %s, %s, %s: status %d" % (
                "ok  " if good else "FAIL", test.stem, level, "as the port" if on else "without the port's part",
                done.returncode))
            if not good:
                print((done.stdout + done.stderr)[-2000:])
    print("network limits: %d of %d pass" % (total - failed, total))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
