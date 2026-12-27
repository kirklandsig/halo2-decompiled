"""Write version.txt to identify the build in a player's folder and in support reports.

The file gives the commit, its date and the folder date. It flags changes to tracked
files under port, src or include. It also flags changes if Git identifies the commit
but the status command exits with an error. If the commit is unknown or either
command cannot run or times out, the source is unknown.
"""

import pathlib
import re
import subprocess
import time

ROOT = pathlib.Path(__file__).resolve().parents[2]
NAME = "version.txt"
SOURCES = ("port", "src", "include")


def git(*words):
    p = subprocess.run(["git", "-C", str(ROOT)] + list(words), capture_output=True, text=True, timeout=60)
    return p.stdout if p.returncode == 0 else None


def text(made=None):
    """Return the contents of version.txt without personal names or paths.
    made is the folder's timestamp in seconds since the epoch. None uses the current time.
    The folder date is in UTC."""
    try:
        head = git("log", "-1", "--format=%h %cs", "--abbrev=10")
        changed = git("status", "--porcelain", "--untracked-files=no", "--", *SOURCES)
    except (OSError, subprocess.TimeoutExpired):
        head = changed = None
    source = "not known"
    if head and re.fullmatch(r"[0-9a-f]{10,11} \d{4}-\d\d-\d\d\n", head):
        commit, day = head.split()
        source = "%s of %s%s" % (commit, day, "" if changed == "" else ", with changes after it")
    return "Halo 2 (native port)\nSource: %s\nThis folder was made on %s\n" % (
        source, time.strftime("%Y-%m-%d", time.gmtime(made)))


def write(folder, ends="\n"):
    (folder / NAME).write_bytes(text().replace("\n", ends).encode("ascii"))
