#!/usr/bin/env python3
"""Run game functions on the host and compare their results with the console's.

    python3 port/compat/console_results_test.py                      every test
    python3 port/compat/console_results_test.py tree_cells 'dir*'    these alone

Each .cpp file of port/compat/console_results is one test: it says what can go wrong, includes the game's file and
calls its function. The console's numbers come from its processor's rules and from the order of the calls in the
game's source, which the console's compiler turns into the console's own code. Nothing here reads the player's executable. Each test is built as the game is, at both levels: without optimization,
as port/link.py builds it by default, and with the flags of the player's build. Three marks at a file's head change that:

    // @with FILE ...     files that are linked with it
    // @flags WORD ...    more words for the compiler
    // @only -O2: WHY     only this level

With no arguments, also check the lifetime of the playlist name in the compiler's output.
Needs clang and a 32-bit host C library. Exits with 0 if at least one test runs and all checks pass."""

import concurrent.futures
import fnmatch
import re
import sys
import tempfile

import game_tests

FOLDER = "port/compat/console_results"
# Keep the file name for existing commands. Light kind and projection mode are separate fields.
TITLES = {"light_kind_without_a_case": "light projection mode without a case"}


def levels_of(compiler, source):
    only = [words.split(":")[0] for words in game_tests.words_of(source, "only")]
    return [level for level in compiler.levels if not only or level in only]


def playlist_name_lives(compiler, folder):
    """Check that the widget copies the playlist name before its 32-byte buffer goes out of scope.
    Treat the last indirect thiscall in bind_item_row as the widget's copy.
    Return True if that call follows matchmaking_hopper_get_name and precedes
    LLVM's marker for the end of the buffer's lifetime. Check the marker directly
    because the bytes can survive on the stack."""
    command = compiler.command(game_tests.source_tree.path_of("settings_and_options_screens.cpp"), folder,
                               plain_floats=True)
    code = game_tests.run(command + ["-O2", "-S", "-emit-llvm", "-o", "-"]).stdout
    row = re.search(r"^define [^\n]*bind_item_row@c_playlist_saved_game_file_list.*?^}", code, re.M | re.S)
    if not row:
        return False
    body = row.group()
    end = body.index("@llvm.lifetime.end.p0(i64 32,")
    return body.index("matchmaking_hopper_get_name") < body.rindex("call x86_thiscallcc void %") < end


def main():
    compiler = game_tests.Compiler()
    wanted = sys.argv[1:] or ["*"]
    tests = [p for p in game_tests.tests_in(FOLDER) if any(fnmatch.fnmatch(p.stem, w) for w in wanted)]
    failed = 0
    with tempfile.TemporaryDirectory() as folder, concurrent.futures.ThreadPoolExecutor(4) as pool:
        runs = []
        for test in tests:
            sources = game_tests.sources_for(test)
            more = game_tests.directive_words(test, "flags")
            for level in levels_of(compiler, test):
                runs.append((test.stem, level, pool.submit(game_tests.build_and_run, compiler, sources,
                                                           compiler.levels[level] + more,
                                                           "%s/%s%s" % (folder, test.stem, level))))
        for name, level, run in runs:
            done = run.result()
            failed += done.returncode != 0
            title = TITLES.get(name, name.replace("_", " "))
            print("%s, %s: exit %d" % (title, level, done.returncode))
            for line in (done.stdout + done.stderr[-2000:]).strip().splitlines():
                print("    " + line)
        count = len(runs)
        if not sys.argv[1:]:
            good = playlist_name_lives(compiler, folder)
            print("the name of a playlist's row lives until it is copied: %s" % ("ok" if good else "FAIL"))
            failed, count = failed + (not good), count + 1
    print("console results: %d of %d runs pass" % (count - failed, count))
    return 1 if failed or not runs else 0


if __name__ == "__main__":
    if "-h" in sys.argv[1:] or "--help" in sys.argv[1:]:
        print(__doc__)
        sys.exit(0)
    sys.exit(main())
