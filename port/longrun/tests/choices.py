"""Runs test_actions.py, the checks of the made-up player's own choices, as one subject of evening_test.py. Its checks are unittest's
and import files in port/longrun by their plain names, so they run in a program of their own, from port/longrun."""

import re
import subprocess
import sys

from tests.checks import ROOT, check


def choices(folder):
    """Run the player's choice tests and return 1 if any fail, any are skipped or none run.
    Print the full report on failure."""
    done = subprocess.run([sys.executable, "-B", "-m", "unittest", "tests.test_actions"], cwd=ROOT / "port" / "longrun",
                          capture_output=True, text=True)
    counted = re.search(r"^Ran ([1-9][0-9]*) tests? in ", done.stderr, re.M)
    return check(done.returncode == 0 and counted and done.stderr.rstrip().endswith("\nOK"),
                 "the made-up player's own choices: %s checks reported" % (counted.group(1) if counted else "no"), done.stderr.strip())
