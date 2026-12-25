#!/usr/bin/env python3
"""port/winplay/test.py: checks the harness with no game data, no Windows image and no Wine.

    python3 port/winplay/test.py            # every check
    python3 port/winplay/test.py -k stop    # the checks whose name has 'stop'

The checks are in tests/, a file for each part of the harness. Whole runs go against stand-ins for port/link.py and for Wine
(tests/stage.py) that write what a build and a run write; the player walks and fights in stand-in levels (tests/worlds.py,
level_worlds.py, fight_worlds.py). Every HALO2_PORT_* setting is cleared first. Scratch files go to a folder under
build/winplay, and the stand-in Wine's prefix, which may not be inside the checkout, beside the harness's own; both are
deleted as a check ends. Python 3, standard library only."""

import argparse
import importlib
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
PORT = os.path.dirname(HERE)
sys.path.append(PORT)
sys.dont_write_bytecode = True      # no __pycache__ left in port/

import test_settings  # noqa: E402  (port/test_settings.py)

for _name in [n for n in os.environ if n.startswith("HALO2_PORT_")]:
    del os.environ[_name]

from winplay.paths import OUT  # noqa: E402
from winplay.tests.support import CHECKS, Skip  # noqa: E402

for _file in sorted(os.listdir(os.path.join(HERE, "tests"))):
    if _file.startswith("test_") and _file.endswith(".py"):
        importlib.import_module("winplay.tests." + _file[:-3])


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("-k", help="only the checks whose name has this text")
    args = ap.parse_args()
    test_settings.own(os.path.join(OUT, "test-root"))
    failed = 0
    for fn in CHECKS:
        if args.k and args.k not in fn.__name__:
            continue
        try:
            note = fn()
            print("PASS  %s%s" % (fn.__name__, ": " + note if note else ""))
        except Skip as e:
            print("SKIP  %s: %s" % (fn.__name__, e))
        except Exception as e:                  # (whatever it is, the other checks still run)
            failed += 1
            print("FAIL  %s: %s: %s" % (fn.__name__, type(e).__name__, str(e)[:1500]))
    print("port/winplay/test.py: %s" % ("%d check%s failed" % (failed, "" if failed == 1 else "s") if failed
                                        else "every check passed"))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
