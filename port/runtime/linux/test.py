#!/usr/bin/env python3
"""port/runtime/linux/test.py: tests what a player of the Linux port starts.

    python3 port/runtime/linux/test.py [CASE ...]

check-pc.sh, the check of the PC, runs on made-up PCs (check_pc_checks.py;
CASE: only the ones with these names, and nothing else of this test). play.sh,
the game's start file, runs in every situation a player can start it in
(play_checks.py), and make-report.sh with a made-up person's names in all it
reads (report_checks.py). Every shell on this system out of SHELLS runs all of
it. older_linux_checks.py is about the program itself on an older Linux.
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
        wrong += [] if good else [what]
    for shell in shells:
        found, count = check_pc_checks(shell, names)
        checks = [] if names else play_checks(shell) + report_checks(shell)
        wrong += ["%s: %s" % (shell, what) for what in found + [what for what, good in checks if not good]]
        print("%s: check-pc.sh on %d PCs, play.sh and make-report.sh %d checks" % (shell, count, len(checks)))
    for what in wrong:
        print("FAIL: " + what)
    print("%d fail" % len(wrong) if wrong else "all as they must be (%s)" % ", ".join(shells))
    return 1 if wrong else 0


if __name__ == "__main__":
    sys.exit(main())
