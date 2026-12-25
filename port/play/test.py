#!/usr/bin/env python3
"""port/play/test.py: runs the checks of port/play (tests/), without the game's data.

    python3 port/play/test.py            # every check
    python3 port/play/test.py -k frames  # the checks whose name has 'frames'

Every HALO2_PORT_DRIVE_* setting is cleared first. Python 3, standard library only; scratch files go to a folder of
their own under build/play, which is deleted at the end."""
import argparse
import os
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.append(os.path.dirname(HERE))
sys.dont_write_bytecode = True              # (no compiled copies left in port/play, nor by the programs checks start)
os.environ["PYTHONDONTWRITEBYTECODE"] = "1"
import test_settings  # noqa: E402  (port/test_settings.py)
from tests import common  # noqa: E402
from tests import difficulty, kept, maps, pad_scripts, planner_ways, reports, runs, tutorial_script  # noqa: E402, F401
from tests import driver_aim, driver_beside, driver_begins, driver_fight, driver_flights  # noqa: E402, F401
from tests import driver_later, driver_later_walk, driver_levels, driver_menus  # noqa: E402, F401
from tests import driver_level4, driver_level5, driver_level6, driver_level7, driver_level7_top  # noqa: E402, F401
from tests import driver_retreat, driver_second, driver_vehicles, driver_view  # noqa: E402, F401
from tests import driver_walk, driver_weapons  # noqa: E402, F401


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("-k", default="", help="only the checks whose name has this")
    args = ap.parse_args()
    test_settings.own(os.path.join(common.ROOT, "build", "play", "test-root"))
    count = {"pass": 0, "FAIL": 0, "skip": 0}
    try:
        for fn in common.CHECKS:
            if args.k not in fn.__name__:
                continue
            how, why, modules = "pass", "", dict(sys.modules)
            try:
                fn()
            except common.Skip as e:
                how, why = "skip", ": %s" % e
            except Exception as e:          # (every check is reported)
                how, why = "FAIL", ": %s: %s" % (type(e).__name__, e)
            sys.modules.update(modules)     # (the driver's loader drops its files, to have them loaded again)
            count[how] += 1
            print("%s  %s%s" % (how, fn.__name__, why))
    finally:
        for folder in common.SCRATCH:
            shutil.rmtree(folder, ignore_errors=True)
    print("port/play test: %d passed, %d failed, %d skipped" % (count["pass"], count["FAIL"], count["skip"]))
    return 1 if count["FAIL"] else 0


if __name__ == "__main__":
    sys.exit(main())
