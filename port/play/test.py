#!/usr/bin/env python3
"""port/play/test.py: runs the checks of port/play (tests/), without the game's data.

    python3 port/play/test.py            # every check
    python3 port/play/test.py -k frames  # the checks whose name has 'frames'

First it clears the caller's settings for the port, its folders and the gamepads, and sets HALO2_PORT_ROOT to the
tests' own folder, build/play/test-root (test_settings.own). Each check has a process of its own, and some of them run side by
side. The Python code uses only the standard library. The runtime reader check also uses clang, nm and a
32-bit Linux build environment. A check's scratch files go to a folder of its own under build/play, which is
deleted at its end."""
import argparse
import multiprocessing
import os
import shutil
import sys
from collections import deque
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


def one_check(check):
    """Run one check, remove its scratch folders and print the result. Exit with the result's index in OUTCOMES."""
    how, why = "pass", ""
    try:
        check()
    except common.Skip as e:
        how, why = "skip", ": %s" % e
    except (Exception, SystemExit) as e:    # (every check is reported)
        how, why = "FAIL", ": %s: %s" % (type(e).__name__, e)
    finally:
        for folder in common.SCRATCH:
            shutil.rmtree(folder, ignore_errors=True)
    print("%s  %s%s" % (how, check.__name__, why), flush=True)
    sys.exit(OUTCOMES.index(how))


def side_by_side(checks, max_jobs):
    """Run up to max_jobs checks at once and return their outcomes.
    Fork here because a Pool can fork from a thread while another thread holds a lock the child needs."""
    fork = multiprocessing.get_context("fork")
    waiting, running, outcomes = deque(checks), [], []
    while waiting or running:
        while waiting and len(running) < max_jobs:
            check = waiting.popleft()
            process = fork.Process(target=one_check, args=(check,), name=check.__name__)
            process.start()
            running.append(process)
        connection.wait([process.sentinel for process in running])
        for process in running.copy():
            status = process.exitcode
            if status is None:
                continue
            running.remove(process)
            if status in range(len(OUTCOMES)):
                outcomes.append(OUTCOMES[status])
            else:
                print("FAIL  %s: its process ended with %d" % (process.name, status), flush=True)
                outcomes.append("FAIL")
    return outcomes


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("-k", default="", help="only the checks whose name has this")
    ap.add_argument("-j", type=int, default=4, help="how many checks run side by side (4)")
    args = ap.parse_args()
    test_settings.own(os.path.join(common.ROOT, "build", "play", "test-root"))
    checks = (fn for fn in common.CHECKS if args.k in fn.__name__)
    outcomes = side_by_side(checks, max(1, args.j))
    print("port/play test: %d passed, %d failed, %d skipped" % tuple(map(outcomes.count, OUTCOMES)))
    return 1 if "FAIL" in outcomes or not outcomes else 0


if __name__ == "__main__":
    sys.exit(main())
