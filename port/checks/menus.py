#!/usr/bin/env python3
"""port/checks/menus.py: the menu paths of port/menus played under the checkers, and what they find sorted as run.py does.

    python3 port/checks/menus.py --part menus --data DIR        # the paths of one copy with no game
    python3 port/checks/menus.py settings 'profile-*' --data DIR
    python3 port/checks/menus.py --part menus --windows --data DIR      # on the Windows program, under Wine

What follows is port/menus/suite.py's own: its parts and paths, --copies, --resume. menus_runner.py puts the checkers into
each game.

The reports lie in build/checks/menus/, those of each group of paths in a folder with its first path's name, and findings.tsv
and summary.txt beside them. The Windows program has the undefined-behaviour checker alone; build/checks/menus-windows/ has a
folder for each path, whose stderr.txt holds its reports.

The exit status is 1 when a finding is new and the set's own otherwise. A path that goes wrong here and right without the
checkers went wrong by their slowness."""

import signal
import subprocess
import sys

from menus_runner import CHECKS, FOLDER, WINDOWS, checks, windows_map

SUITE = checks.ROOT / "port" / "menus" / "suite.py"
PLAYS_NOTHING = {"--list", "--table", "--help", "-h"}


def report(windows):
    """Sorts what the paths' programs wrote; the number of new findings."""
    if windows:
        return checks.reports.report(WINDOWS, sorted(WINDOWS.glob("*/stderr.txt")), program_map=windows_map())
    return checks.reports.report(FOLDER, sorted(FOLDER.glob("*/log.*")))


def play(command):
    """Runs the suite; its exit status. Asked to end, it is the suite that ends its games and writes its table, and what
    they found is sorted all the same."""
    suite, asked = None, []

    def pass_on(number, frame):
        if suite:
            suite.send_signal(number)
        else:
            asked.append(number)
    for number in (signal.SIGINT, signal.SIGTERM):      # (before it starts: else a suite could play on by itself)
        signal.signal(number, pass_on)
    suite = subprocess.Popen(command, cwd=checks.ROOT)
    for number in asked:
        suite.send_signal(number)
    return suite.wait()


def main(words):
    windows, plays = "--windows" in words, not PLAYS_NOTHING & set(words)
    if plays and "--resume" not in words:
        for old in WINDOWS.glob("*/stderr.txt") if windows else FOLDER.glob("*/log.*"):
            old.unlink()
    status = play([sys.executable, str(SUITE), "--runner", str(CHECKS / "menus_runner.py")] + words)
    return 1 if plays and report(windows) else status


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
