"""The files of the saves under a run's drives: the whole ones, and those that a save has not finished."""

import hashlib
import pathlib

SIDE, WHOLE = ".port-new-", ".port-whole"               # a save's file while it is written, and before it has its name (port/runtime)
LEFT_SECONDS = 30       # a save clears away an unfinished file that is older than that (PORT_SAVE_LEFT_SECONDS, port/runtime/saves.c)


def saves(drives):
    """({file: its sum} of the saves' files, the names of those that are not finished) under a run's drives. (Files of the port's own
    lie beside them: one marks on Windows that the game runs, another keeps room for a save.)"""
    whole, unfinished = {}, []
    for path in sorted(pathlib.Path(drives, "u").rglob("*")):
        if path.is_file() and not path.name.startswith("port~saves."):
            name = str(path.relative_to(drives))
            if SIDE in name or name.endswith(WHOLE):
                unfinished.append(name)
            else:
                whole[name] = hashlib.sha1(path.read_bytes()).hexdigest()
    return whole, unfinished


def left_too_young(drives, now):
    """The seconds until every unfinished file of the saves is old enough for the next save to clear it away."""
    ages = [now - pathlib.Path(drives, name).stat().st_mtime for name in saves(drives)[1]]
    return max(0.0, LEFT_SECONDS + 2 - min(ages)) if ages else 0.0


def judge_left(unfinished):
    """After a start that ended as it should nothing half written may lie beside the saves."""
    return ["%d files of a save that was not finished are left" % len(unfinished)] if unfinished else []
