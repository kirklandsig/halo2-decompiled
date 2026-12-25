"""What a compiler said of a file it refused."""

import re

ERROR_RE = re.compile(r"^(?P<file>[^:\n]+?):(?P<line>\d+):(?:(?P<col>\d+):)? (?:fatal )?error: (?P<msg>.*)$", re.M)
DRIVER_ERROR_RE = re.compile(r"^(?:\S+: )?(?:fatal )?error: (?P<msg>.*)$", re.M)


def first_error(log):
    """(the file, the line, the words) of a log's first error; None and 0 where it names no place."""
    m = ERROR_RE.search(log)
    if m:
        return m.group("file"), int(m.group("line")), m.group("msg").strip()
    m = DRIVER_ERROR_RE.search(log)
    if m:
        return None, 0, m.group("msg").strip()
    lines = log.strip().splitlines()
    return None, 0, lines[-1] if lines else "(no message)"
