#!/usr/bin/env python3
"""port/winplay/test.py: checks the harness with no game data, no Windows image and no Wine.

    python3 port/winplay/test.py            # every check
    python3 port/winplay/test.py -k stop    # the checks whose name has 'stop'
    python3 port/winplay/test.py -j 8       # eight at once and not four

The checks live in tests/. Whole runs expect stand-ins for port/link.py and Wine from winplay.tests.stage.
The player walks and fights in simulated levels (tests/worlds.py, level_worlds.py and fight_worlds.py).

The runner clears inherited HALO2_PORT_* settings. Each check has a process of its own, and some of them run side by side.
It keeps its scratch files under build/winplay.
The stand-in Wine's prefix goes beside the harness's own prefix, outside the checkout.
Both temporary folders are removed when the check ends. The Python code uses only the standard library.
Some checks also run external commands such as pgrep and sleep."""

import argparse
import collections
import importlib
import multiprocessing
import os
import sys
from multiprocessing import connection

HERE = os.path.dirname(os.path.abspath(__file__))
PORT = os.path.dirname(HERE)
sys.path.append(PORT)
sys.dont_write_bytecode = True      # no __pycache__ left in port/

import test_settings  # noqa: E402  (port/test_settings.py)

for _name in [n for n in os.environ if n.startswith("HALO2_PORT_")]:
    del os.environ[_name]

from winplay.paths import OUT  # noqa: E402
from winplay.tests.support import CHECKS, Skip  # noqa: E402

# Importing each test module registers its @check functions in CHECKS.
for _file in sorted(os.listdir(os.path.join(HERE, "tests"))):
    if _file.startswith("test_") and _file.endswith(".py"):
        importlib.import_module("winplay.tests." + _file[:-3])


# A check's process ends with the number of its outcome here. Python itself ends with 1 after an error that nobody caught, so
# 1 has to be a failure.
OUTCOMES = ("PASS", "FAIL", "SKIP")


def one_check(fn):
    """Run a check, print its line and end the process with its outcome."""
    how, note = "PASS", None
    try:
        note = fn()
    except Skip as e:
        how, note = "SKIP", e
    except (Exception, SystemExit) as e:        # (whatever it is, the check has its line)
        how, note = "FAIL", "%s: %s" % (type(e).__name__, str(e)[:1500])
    print("%s  %s%s" % (how, fn.__name__, ": %s" % note if note else ""), flush=True)
    sys.exit(OUTCOMES.index(how))


def side_by_side(checks, max_jobs):
    """Run the checks in processes of their own, max_jobs at once, and return their outcomes.
    Each is forked from this thread, the only one. A Pool starts new processes in the place of old ones from a thread of
    its own, and those can inherit a lock that another thread holds just then."""
    fork, pending_checks, running, outcomes = multiprocessing.get_context("fork"), collections.deque(checks), [], []
    while pending_checks or running:
        while pending_checks and len(running) < max_jobs:
            check = pending_checks.popleft()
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
                outcomes.append("FAIL")
                print("FAIL  %s: its process ended with %d" % (process.name, status), flush=True)
    return outcomes


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("-k", default="", help="only the checks whose name has this text")
    ap.add_argument("-j", type=int, default=4, help="how many checks run side by side (4)")
    args = ap.parse_args()
    test_settings.own(os.path.join(OUT, "test-root"))
    outcomes = side_by_side([fn for fn in CHECKS if args.k in fn.__name__], max(1, args.j))
    print("port/winplay/test.py: %d passed, %d failed, %d skipped" % tuple(map(outcomes.count, OUTCOMES)))
    return 1 if "FAIL" in outcomes or not outcomes else 0


if __name__ == "__main__":
    sys.exit(main())
