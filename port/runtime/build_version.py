"""port/runtime/build_version.py: version.txt, which says which build of the
port a player's folder holds. pc_check.py and linux/folder.py, which fill the
folder on the two systems, write it, and the file a player sends to somebody
who helps begins with it (windows/report.c, linux/check-pc.sh).

It names the source: the commit, its day, and whether files under port, src or
include were changed after it. The day the folder was made is there too.
Outside a checkout, or with no git, it says that the source is not known.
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
    """the file's lines, without a name of anybody or of a folder"""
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
