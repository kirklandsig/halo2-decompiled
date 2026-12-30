#!/usr/bin/env python3
"""port/checks/menus.py: the menu paths of port/menus played under the checkers, and what they find sorted as run.py does.

    python3 port/checks/menus.py --part menus --data DIR        # the paths of one copy with no game
    python3 port/checks/menus.py settings 'profile-*' --data DIR
    python3 port/checks/menus.py --part menus --windows --data DIR      # on the Windows program, under Wine
    python3 port/checks/menus.py --threads --part link-games --data DIR # with the race detector instead, on either system

Every word but --threads goes to port/menus/suite.py as it is: its parts and paths, --copies, --resume, --windows.
menus_runner.py puts the checkers into each game.

The reports lie in build/checks/menus/, those of each group of paths in a folder with its first path's name, and findings.tsv
and summary.txt beside them; those of --threads in build/checks/menus-threads/. The Windows program has the
undefined-behavior checker alone; build/checks/menus-windows/, or menus-threads-windows/, has a folder for each path, whose
stderr.txt holds its reports.

The exit status is 1 when a finding is new and the suite's own otherwise. With --threads it is not 0 when no program had the
race detector in it, or when the detector ended a path's program or had no room for something. A path that goes wrong here
and right without the checkers went wrong by their slowness."""

import os
import signal
import subprocess
import sys

from menus_runner import (
    CHECKS, FOLDER, THREADS, THREADS_SETTING, WINDOWS, WINDOWS_THREADS, checks, windows_files)
import race_reports

SUITE = checks.ROOT / "port" / "menus" / "suite.py"
PLAYS_NOTHING = {"--list", "--table", "--help", "-h"}


def reports_in(folder):
    """The files with what the paths' programs wrote."""
    return sorted(folder.glob("*/stderr.txt" if folder in (WINDOWS, WINDOWS_THREADS) else "*/log.*"))


def report(folder):
    """Sorts what the paths' programs wrote; the number of new findings."""
    # (the race detector's reports name the program, and those of the other checker need its map)
    program_map = windows_files(folder)[1] if folder == WINDOWS else None
    return checks.reports.report(folder, reports_in(folder), program_map=program_map)


def was_looked_at(folder):
    """Whether a path's program had the race detector in it: races.c begins what such a program writes with the program's name."""
    return bool(race_reports.PROGRAM_LINE.search(checks.reports.read_logs(reports_in(folder))[0]))


def say_not_clean(folder):
    """Says it when the race detector ended a path's program or had no room for something (run.py's say_not_clean); whether it
    was so. A game that ended early for another reason is a path gone wrong, which the suite's own status tells."""
    logs = reports_in(folder)
    # (port/menus/runner names the folder of a Windows play menus-PATH)
    paths = sorted({log.parent.name.removeprefix("menus-") for log in logs
                    if race_reports.race_limits(checks.reports.read_logs([log])[0])})
    return checks.say_not_clean(logs, "the table above says how far the games of %s came" % ", ".join(paths))


def play(command):
    """Runs the suite and returns its exit status. A signal that asks this program to end is passed on to the suite, which
    ends its games and writes its table. This program goes on, so what the games found is sorted all the same."""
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
    windows, threads, plays = "--windows" in words, "--threads" in words, not PLAYS_NOTHING & set(words)
    linux, on_windows = (THREADS, WINDOWS_THREADS) if threads else (FOLDER, WINDOWS)
    folder = on_windows if windows else linux
    if threads:
        words = [word for word in words if word != "--threads"]
        os.environ[THREADS_SETTING] = "1"
    if plays and "--resume" not in words:
        checks.clear_reports(folder, "*/stderr.txt" if windows else "*/log*")
    status = play([sys.executable, str(SUITE), "--runner", str(CHECKS / "menus_runner.py")] + words)
    if not plays:
        return status
    new, not_clean = report(folder), say_not_clean(folder)
    if new:
        return 1
    if threads and not was_looked_at(folder):
        print(checks.NOT_LOOKED_AT)
        return status or 1
    return status or int(not_clean)


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
