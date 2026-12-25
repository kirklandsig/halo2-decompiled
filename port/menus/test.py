#!/usr/bin/env python3
"""port/menus/test.py: runs the checks of port/menus (tests/), without the game's data.

    python3 port/menus/test.py            # every check
    python3 port/menus/test.py -k table   # the checks whose name has "table"
    python3 port/menus/test.py -j 12      # twelve side by side

The scripts, the runner's readings against the game's source, its tables, and the measurements against made-up games are
each a file of tests/. Whole passes are played on stand-ins for port/play, port/winplay and the game: 32-bit programs
built with clang, and skipped without it. Every HALO2_PORT_DRIVE_* setting is cleared first. Python 3, standard library
only; scratch files go to folders of their own under build/menus, which are deleted."""
import argparse
import multiprocessing
import os
import sys
import traceback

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


def run_check(name):
    """One check's result: (its name, "ok", "FAILED" or "skipped", why)."""
    check = next(check for check in CHECKS if check.__name__ == name)
    try:
        check()
    except Skip as why:
        return name, "skipped", str(why)
    except AssertionError as why:
        return name, "FAILED", str(why) or traceback.format_exc()
    except Exception:           # (a check that breaks is one check failed, not the end of the others)
        return name, "FAILED", traceback.format_exc()
    return name, "ok", ""


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("-k", default="", help="run only the checks whose name has this")
    ap.add_argument("-j", type=int, default=4, help="how many checks run side by side (4)")
    args = ap.parse_args()
    # (what a check starts writes into no player's folder)
    test_settings.own(os.path.join(ROOT, "build", "menus", "test-root"))
    names = [check.__name__ for check in CHECKS if args.k in check.__name__]
    counts = {"ok": 0, "FAILED": 0, "skipped": 0}
    # a process for each check: what one changes of the runner or the environment never reaches another
    with multiprocessing.get_context("fork").Pool(max(1, args.j), maxtasksperchild=1) as pool:
        for name, result, why in pool.imap(run_check, names, chunksize=1):
            counts[result] += 1
            print("%-7s %s%s" % (result, name, ": " + why if why else ""), flush=True)
    print("%d passed, %d failed, %d skipped" % (counts["ok"], counts["FAILED"], counts["skipped"]))
    return 1 if counts["FAILED"] or not names else 0


if __name__ == "__main__":
    sys.exit(main())
