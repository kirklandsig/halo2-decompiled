#!/usr/bin/env python3
"""port/menus/test.py: runs the checks of port/menus (tests/), without the game's data.

    python3 port/menus/test.py            # every check
    python3 port/menus/test.py -k table   # the checks whose name has "table"
    python3 port/menus/test.py -j 12      # twelve side by side

Importing the modules in tests/ registers their @check functions in CHECKS.
They check scripts, compare the runner's readings with the game's source, and test tables and simulated games.
Whole runs use stand-ins for the harnesses and the game. Building the stand-in game needs 32-bit clang support.
This script clears HALO2_PORT_DRIVE_* before it imports the checks, so that none finds the player's game data."""
import argparse
import multiprocessing
import os
import sys
import traceback
from multiprocessing import connection

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.append(os.path.join(ROOT, "port"))
sys.dont_write_bytecode = True              # (no compiled copies left in port/menus)
for name in list(os.environ):
    if name.startswith("HALO2_PORT_DRIVE_"):
        del os.environ[name]
import test_settings  # noqa: E402  (port/test_settings.py)
from tests.common import CHECKS, Skip  # noqa: E402
from tests import script_copies, script_games, script_links, script_rules, ready_steps  # noqa: E402, F401
from tests import readings, tables, whole_runs, whole_set  # noqa: E402, F401
from tests import films_and_opening, pictures_and_frames, saves_kept  # noqa: E402, F401
from tests import campaign, fights_and_walks, game_rules, map_packs  # noqa: E402, F401
from tests import profile_and_variant, things_carried, vehicles  # noqa: E402, F401


OUTCOMES = ("ok", "FAILED", "skipped")      # what a check's process ends with, by its exit status


def run_check(name):
    """Run a check, print its line and end this process with the outcome's place in OUTCOMES."""
    outcome, why = "ok", ""
    try:
        next(check for check in CHECKS if check.__name__ == name)()
    except Skip as e:
        outcome, why = "skipped", str(e)
    except AssertionError as e:
        outcome, why = "FAILED", str(e) or traceback.format_exc()
    except (Exception, SystemExit):           # (a check that breaks is one check failed, not the end of the others)
        outcome, why = "FAILED", traceback.format_exc()
    print("%-7s %s%s" % (outcome, name, ": " + why if why else ""), flush=True)
    sys.exit(OUTCOMES.index(outcome))


def side_by_side(names, most):
    """Run the checks, MOST at a time, and return their outcomes. Each has a process of its own: what one changes of the
    runner or the environment never reaches another. This process forks them all, so give it no second thread: a lock
    that such a thread holds at the fork, the output's while it prints, would stay shut in the new process for good."""
    if len(set(names)) != len(names):
        raise ValueError("duplicate menu check name")
    fork, waiting, going, outcomes = multiprocessing.get_context("fork"), list(names), [], []
    while waiting or going:
        while waiting and len(going) < most:
            name = waiting.pop(0)
            going.append(fork.Process(target=run_check, args=(name,), name=name))
            going[-1].start()
        connection.wait([p.sentinel for p in going])
        for p in [p for p in going if p.exitcode is not None]:
            going.remove(p)
            if p.exitcode not in range(len(OUTCOMES)):
                print("FAILED  %s: its process ended with %d" % (p.name, p.exitcode), flush=True)
            outcomes.append(OUTCOMES[p.exitcode] if p.exitcode in range(len(OUTCOMES)) else "FAILED")
    return outcomes


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("-k", default="", help="run only the checks whose name has this")
    ap.add_argument("-j", type=int, default=4, help="how many checks run side by side (4)")
    args = ap.parse_args()
    # Give programs started by the checks their own root so they leave the player's files alone.
    test_settings.own(os.path.join(ROOT, "build", "menus", "test-root"))
    outcomes = side_by_side([check.__name__ for check in CHECKS if args.k in check.__name__], max(1, args.j))
    print("%d passed, %d failed, %d skipped" % tuple(map(outcomes.count, OUTCOMES)))
    return 1 if "FAILED" in outcomes or not outcomes else 0


if __name__ == "__main__":
    sys.exit(main())
