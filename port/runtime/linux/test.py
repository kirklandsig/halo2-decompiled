#!/usr/bin/env python3
"""port/runtime/linux/test.py: tests what a player of the Linux port starts.

    python3 port/runtime/linux/test.py [CASE ...]

Run check-pc.sh on made-up PCs, play.sh with a stand-in game and make-report.sh
with a made-up player's details. Repeat for each installed shell in SHELLS.
Check the program's glibc requirements once (older_linux_checks.py).

With CASE arguments, run only the named PC cases, the text checks and the first
case, a PC in order whose lines the others are compared with.
"""

import pathlib
import shutil
import sys

sys.dont_write_bytecode = True
# this folder's own files, the runtime's and the port's
sys.path[:0] = [str(folder) for folder in pathlib.Path(__file__).resolve().parents[:3]]
import test_settings
from check_pc_checks import check_pc_checks, text_problems
from older_linux_checks import older_linux_checks
from play_checks import play_checks
from report_checks import report_checks
from stand_ins import OUT, ROOT

SHELLS = ("dash", "bash", "ksh", "mksh", "zsh")


def main():
    test_settings.own(ROOT / "build" / "port" / "pc-check-linux-root", rootless=("halo2-port",))
    names, shells = sys.argv[1:], [shell for shell in SHELLS if shutil.which(shell)]
    if OUT.exists():
        shutil.rmtree(OUT)
    wrong = text_problems()
    for what, good in [] if names else older_linux_checks():
        print("%s: %s" % ("ok" if good else "FAIL", what))
        if not good:
            wrong.append(what)
    for shell in shells:
        found, count = check_pc_checks(shell, names)
        checks = [] if names else play_checks(shell) + report_checks(shell)
        found.extend(what for what, good in checks if not good)
        wrong.extend("%s: %s" % (shell, what) for what in found)
        print("%s: check-pc.sh on %d PCs, play.sh and make-report.sh %d checks" % (shell, count, len(checks)))
    for what in wrong:
        print("FAIL: " + what)
    print("%d fail" % len(wrong) if wrong else "all as they must be (%s)" % ", ".join(shells))
    return 1 if wrong else 0


if __name__ == "__main__":
    if "-h" in sys.argv[1:] or "--help" in sys.argv[1:]:
        print(__doc__)
        sys.exit(0)
    sys.exit(main())
