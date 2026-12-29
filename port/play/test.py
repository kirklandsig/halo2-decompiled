#!/usr/bin/env python3
"""port/play/test.py: runs the checks of port/play (tests/), without the game's data.

    python3 port/play/test.py            # every check
    python3 port/play/test.py -k frames  # the checks whose name has 'frames'

First it clears the caller's settings for the port, its folders and the gamepads, and sets HALO2_PORT_ROOT to the
tests' own folder, build/play/test-root (test_settings.own). Each check has a process of its own, and some of them run side by
side. Python 3, standard library only; a check's scratch files go to a folder of its own under build/play, which is
deleted at its end."""
import argparse
import multiprocessing
import os
import shutil
import sys
from multiprocessing import connection

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.append(os.path.dirname(HERE))
sys.dont_write_bytecode = True              # (no compiled copies left in port/play, nor by the programs checks start)
os.environ["PYTHONDONTWRITEBYTECODE"] = "1"
import test_settings  # noqa: E402  (port/test_settings.py)
from tests import common  # noqa: E402
# Importing each test module registers its @check functions in common.CHECKS.
from tests import difficulty, kept, maps, pad_scripts, planner_ways, reports, runs, tutorial_script  # noqa: E402, F401
from tests import driver_aim, driver_beside, driver_begins, driver_both_hands  # noqa: E402, F401
from tests import driver_fight, driver_flights  # noqa: E402, F401
from tests import driver_later, driver_later_walk, driver_levels, driver_menus  # noqa: E402, F401
from tests import driver_level4, driver_level5, driver_level6, driver_level7, driver_level7_top  # noqa: E402, F401
from tests import driver_retreat, driver_second, driver_state, driver_swarms  # noqa: E402, F401
from tests import driver_vehicles, driver_view  # noqa: E402, F401
from tests import driver_walk, driver_weapons  # noqa: E402, F401

OUTCOMES = ("pass", "FAIL", "skip")         # what a check's process answers with, by its exit code


def one_check(name):
    """Run one named check, remove its scratch folders and print the result. Exit with the result's index in OUTCOMES."""
    how, why = "pass", ""
    try:
        next(fn for fn in common.CHECKS if fn.__name__ == name)()
    except common.Skip as e:
        how, why = "skip", ": %s" % e
    except (Exception, SystemExit) as e:    # (every check is reported)
        how, why = "FAIL", ": %s: %s" % (type(e).__name__, e)
    finally:
        for folder in common.SCRATCH:
            shutil.rmtree(folder, ignore_errors=True)
    print("%s  %s%s" % (how, name, why), flush=True)
    sys.exit(OUTCOMES.index(how))


def side_by_side(names, max_jobs):
    """Run up to max_jobs checks at once and return their outcomes.
    Fork here because a Pool can fork from a thread while another thread holds a lock the child needs."""
    fork, waiting, going, outcomes = multiprocessing.get_context("fork"), list(names), [], []
    while waiting or going:
        while waiting and len(going) < max_jobs:
            name = waiting.pop(0)
            going.append(fork.Process(target=one_check, args=(name,), name=name))
            going[-1].start()
        connection.wait([p.sentinel for p in going])
        for p in [p for p in going if p.exitcode is not None]:
            going.remove(p)
            how = OUTCOMES[p.exitcode] if p.exitcode in range(len(OUTCOMES)) else None
            if how is None:
                print("FAIL  %s: its process ended with %d" % (p.name, p.exitcode), flush=True)
            outcomes.append(how or "FAIL")
    return outcomes


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("-k", default="", help="only the checks whose name has this")
    ap.add_argument("-j", type=int, default=4, help="how many checks run side by side (4)")
    args = ap.parse_args()
    test_settings.own(os.path.join(common.ROOT, "build", "play", "test-root"))
    outcomes = side_by_side([fn.__name__ for fn in common.CHECKS if args.k in fn.__name__], max(1, args.j))
    print("port/play test: %d passed, %d failed, %d skipped" % tuple(map(outcomes.count, OUTCOMES)))
    return 1 if "FAIL" in outcomes or not outcomes else 0


if __name__ == "__main__":
    sys.exit(main())
