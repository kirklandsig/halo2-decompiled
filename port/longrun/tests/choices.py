"""Runs test_actions.py, the checks of the made-up player's own choices, as one subject of evening_test.py. Its checks are unittest's
and import this folder's files by their plain names, so they run in a program of their own, from port/longrun."""

import re
import subprocess
import sys

from tests.checks import ROOT, check


def choices(folder):
    """Fails too when no check ran. The report of a check that fails is printed whole."""
    done = subprocess.run([sys.executable, "-B", "-m", "unittest", "tests.test_actions"], cwd=ROOT / "port" / "longrun",
                          capture_output=True, text=True)
    counted = re.search(r"^Ran ([1-9][0-9]*) tests? in ", done.stderr, re.M)
    return check(done.returncode == 0 and counted,
                 "the made-up player's own choices: %s checks hold" % (counted.group(1) if counted else "no"), done.stderr.strip())
