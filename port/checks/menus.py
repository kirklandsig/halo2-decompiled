#!/usr/bin/env python3
"""port/checks/menus.py: the menu paths of port/menus played under both checkers, and what they find sorted as run.py does.

    python3 port/checks/menus.py --part menus --data DIR        # the paths of one copy with no game
    python3 port/checks/menus.py settings 'profile-*' --data DIR

What follows is port/menus/suite.py's own: its parts and paths, --copies, --resume. menus_runner.py puts the checkers into each
game.

The reports lie in build/checks/menus/, those of each group of paths in a folder with its first path's name, and findings.tsv
and summary.txt beside them. The exit status is 1 when a finding is new and the set's own otherwise. A path that goes wrong
here and right without the checkers went wrong by their slowness."""

import signal
import subprocess
import sys

from menus_runner import CHECKS, FOLDER, checks

PLAYS_NOTHING = {"--list", "--table", "--help", "-h"}


def main(words):
    if "--windows" in words:
        raise SystemExit("menus.py: these checkers are the Linux program's; states.py --checked --windows has the other's")
    if "--resume" not in words and not PLAYS_NOTHING & set(words):
        for old in FOLDER.glob("*/log.*"):
            old.unlink()
    command = [sys.executable, str(checks.ROOT / "port" / "menus" / "suite.py"), "--runner", str(CHECKS / "menus_runner.py")]
    playing = subprocess.Popen(command + words, cwd=checks.ROOT)
    for number in (signal.SIGINT, signal.SIGTERM):
        # (the set ends its games and writes its table; what they found is sorted all the same)
        signal.signal(number, lambda number, frame: playing.send_signal(number))
    status = playing.wait()
    if PLAYS_NOTHING & set(words):
        return status
    return 1 if checks.reports.report(FOLDER, sorted(FOLDER.glob("*/log.*"))) else status


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
