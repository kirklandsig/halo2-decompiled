#!/usr/bin/env python3
"""Compare the results of game functions with GAME_BUILD on and off.

    python3 port/compat/two_forms_test.py

Each test in port/compat/two_forms includes a game source file and supplies its own inputs.
Build it with GAME_BUILD on for the port and off for the console byte check.
Compare the two builds at -O0 and again with the player's optimization flags.

- With GAME_BUILD on, every result must match the console's where the matched code or
  the processor's rules tell us the answer.
- Each @part line says whether all results for that letter must agree or at least one must differ.

    // @part LETTER agree|differ: WHAT     what the numbers under this letter are

Needs clang with a 32-bit host C library. Prints a line for each; the exit status is 0 when every one passes."""

import array
import concurrent.futures
import re
import sys
import tempfile

import game_tests

FOLDER = "port/compat/two_forms"


def numbers(data):
    """Group the four-word records from numbers.h by part letter.
    Each entry is (console result known, console result, result of this build).
    """
    words, parts = array.array("I", data), {}
    for i in range(0, len(words), 4):
        parts.setdefault(chr(words[i]), []).append(tuple(words[i + 1:i + 4]))
    return parts


def judged(game_build_on, game_build_off, agree):
    """Check one part against the known console results and its @part rule. Return (passed, report)."""
    known = [n for n in game_build_on if n[0]]
    right = sum(console == found for _, console, found in known)
    differ = sum(a[2] != b[2] for a, b in zip(game_build_on, game_build_off))
    same_count = len(game_build_on) == len(game_build_off)
    good = bool(game_build_on) and same_count and right == len(known) and (differ == 0) == agree
    return good, "%d of %d numbers differ without the part%s; with it %s" % (
        differ, len(game_build_on), " (they must not)" if agree else " (so the port needs it)",
        "%d of %d are the console's" % (right, len(known)) if known else "the console's are not known")


def read_form_results(on, off):
    """Decode both runs by part, or return the first failure for all parts at this level."""
    for run in (on, off):
        if run.returncode:
            return None, None, "exit %d\n%s" % (run.returncode, run.stderr.decode(errors="replace")[-1500:])
    return numbers(on.stdout), numbers(off.stdout), None


def main():
    compiler = game_tests.Compiler()
    failed = total = 0
    with tempfile.TemporaryDirectory() as folder, concurrent.futures.ThreadPoolExecutor(4) as pool:
        tests = game_tests.tests_in(FOLDER)
        runs = {(test, level, on): pool.submit(
            game_tests.build_and_run, compiler, [str(test)], flags + ["-UGAME_BUILD", "-DGAME_BUILD=%d" % on],
            "%s/%s%s%d" % (folder, test.stem, level, on), text=False)
            for test in tests for level, flags in compiler.levels.items() for on in (1, 0)}
        for test in tests:
            by_level = {}
            for part in game_tests.words_of(test, "part"):
                letter, form, what = re.fullmatch(r"(\w) (agree|differ): (.*)", part).groups()
                for level in compiler.levels:
                    if level not in by_level:
                        by_level[level] = read_form_results(runs[test, level, 1].result(), runs[test, level, 0].result())
                    on, off, error = by_level[level]
                    if error:
                        good, words = False, error
                    else:
                        good, words = judged(on.get(letter, []), off.get(letter, []), form == "agree")
                    total += 1
                    failed += not good
                    print("%s %s, %s: %s" % ("ok  " if good else "FAIL", what, level, words))
    print("two forms: %d of %d pass" % (total - failed, total))
    return 1 if failed or not total else 0


if __name__ == "__main__":
    if "-h" in sys.argv[1:] or "--help" in sys.argv[1:]:
        print(__doc__)
        sys.exit(0)
    sys.exit(main())
