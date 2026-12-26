#!/usr/bin/env python3
"""Test campaign play with limits of two, three and four players. The tests supply the value that
port_campaign_players() normally reads from HALO2_PORT_CAMPAIGN_PLAYERS (include/campaign_players.h).

Each .cpp file in campaign_players except game.cpp is a separate test. It links the game's own functions
with the players, units and script calls supplied by game.cpp.

    python3 port/compat/campaign_players_test.py                    # all of them
    python3 port/compat/campaign_players_test.py flight options     # these alone

Needs clang with a 32-bit host C library; no game data."""

import concurrent.futures
import os
import sys
import tempfile
from pathlib import Path

import game_tests

TESTS = Path(__file__).resolve().parent / "campaign_players"
SOURCES = ("src/campaign_players.cpp", "src/session_options.cpp", "src/player_relocation.cpp", "src/record_pool.cpp",
           "src/hs_game_evaluators.cpp", "src/player_lifecycle.cpp", "src/player_interaction.cpp",
           "src/object_list_creation.cpp", "src/object_list_storage.cpp", "src/script_object_list.cpp",
           "src/object_memory_and_update.cpp", "src/ai.cpp", "src/ai_vehicle_events.cpp",
           "src/ai_player_vehicle_events.cpp")
# Link the test first, then game.cpp, then the game sources. The first definition of each function wins.
LINK = game_tests.LINK + ["-Wl,--allow-multiple-definition"]


def main():
    tests = sorted(path.stem for path in TESTS.glob("*.cpp") if path.stem != "game")
    unknown = set(sys.argv[1:]) - set(tests)
    if unknown:
        sys.exit("no such test: %s (there are %s)" % (", ".join(sorted(unknown)), ", ".join(tests)))
    tests = sys.argv[1:] or tests
    compiler = game_tests.Compiler()
    with tempfile.TemporaryDirectory() as folder, concurrent.futures.ThreadPoolExecutor(os.cpu_count()) as threads:
        def compiled(source):
            made = os.path.join(folder, Path(source).stem + ".o")
            return made, game_tests.run(compiler.command(str(source), folder) + ["-O1", "-c", "-o", made])

        def tested(test):
            image = os.path.join(folder, test)
            done = game_tests.run(LINK + [objects[test], objects["game"], *(objects[Path(s).stem] for s in SOURCES),
                                          "-lm", "-o", image])
            return done if done.returncode else game_tests.run([image])

        files = SOURCES + tuple(TESTS / (name + ".cpp") for name in ["game"] + tests)
        objects = {}
        for source, (made, done) in zip(files, threads.map(compiled, files)):
            if done.returncode:
                sys.exit("FAIL: %s does not compile: %s" % (source, done.stderr[-1500:]))
            objects[Path(source).stem] = made
        failed = 0
        for test, done in zip(tests, threads.map(tested, tests)):
            failed += done.returncode != 0
            print("%s: %s" % (test, "FAIL (status %d)" % done.returncode if done.returncode else "in order"))
            print((done.stdout + done.stderr)[-3000:], end="")
    print("campaign players: %d of %d tests in order" % (len(tests) - failed, len(tests)))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
