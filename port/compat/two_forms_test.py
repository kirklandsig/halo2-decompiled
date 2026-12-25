#!/usr/bin/env python3
"""port/compat/two_forms_test.py: does a function of the game compute the same with its own part for the whole game
(#if GAME_BUILD) and without it?

    python3 port/compat/two_forms_test.py

Each file of port/compat/two_forms calls such a function, from the game's own file, on made-up input. It is built with
GAME_BUILD on, as the port is, and off, as the console's compiler reads the source for the byte check, both without
optimisation and with the flags of the player's build, and the numbers are compared. Two things must hold:

- with the part, every number is the console's, where that is known: from the order of the calls in the matched code or from
  the processor's rules;
- the two forms agree or differ as the file's head says. Where they differ, the port needs the part.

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
    """The program's output as {part: [(known, console's, found)]}."""
    words, parts = array.array("I", data), {}
    for i in range(0, len(words), 4):
        parts.setdefault(chr(words[i]), []).append(tuple(words[i + 1:i + 4]))
    return parts


def judged(with_part, without, agree):
    """(whether the numbers of one part are as they must be, the same in words)"""
    known = [n for n in with_part if n[0]]
    right = sum(console == found for _, console, found in known)
    differ = sum(a[2] != b[2] for a, b in zip(with_part, without))
    good = bool(with_part) and len(with_part) == len(without) and right == len(known) and (differ == 0) == agree
    return good, "%d of %d numbers differ without the part%s; with it %s" % (
        differ, len(with_part), " (they must not)" if agree else " (so the port needs it)",
        "%d of %d are the console's" % (right, len(known)) if known else "the console's are not known")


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
            for part in game_tests.words_of(test, "part"):
                letter, form, what = re.fullmatch(r"(\w) (agree|differ): (.*)", part).groups()
                for level in compiler.levels:
                    done = [runs[test, level, on].result() for on in (1, 0)]
                    bad = next((d for d in done if d.returncode), None)
                    if bad:
                        good, words = False, "exit %d\n%s" % (bad.returncode, bad.stderr.decode(errors="replace")[-1500:])
                    else:
                        good, words = judged(*(numbers(d.stdout).get(letter, []) for d in done), form == "agree")
                    total += 1
                    failed += not good
                    print("%s %s, %s: %s" % ("ok  " if good else "FAIL", what, level, words))
    print("two forms: %d of %d pass" % (total - failed, total))
    return 1 if failed or not total else 0


if __name__ == "__main__":
    sys.exit(main())
