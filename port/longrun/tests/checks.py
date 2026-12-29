"""One check's line, and where the tests find the repository."""

import pathlib
import sys

ROOT = pathlib.Path(__file__).resolve().parents[3]
sys.path.append(str(ROOT / "tools"))
import source_tree  # noqa: E402


def check(good, what, more=""):
    """Prints a check's line; 1 when it failed."""
    print("%s: %s%s" % ("ok" if good else "FAILED", what, "" if good or not more else " (%s)" % (more,)))
    return 0 if good else 1
