"""List installed save files and files left beside them during a save. Check what remains after exit."""

import hashlib
import pathlib

# The runtime normally writes a SIDE file, renames it to WHOLE after flushing, then gives it the final name.
# It can skip the WHOLE name if the rename fails or write in place if it cannot open a SIDE file.
SIDE, WHOLE = ".port-new-", ".port-whole"
LEFT_SECONDS = 30       # Age threshold for cleanup (PORT_SAVE_LEFT_SECONDS in port/runtime/saves.c).


def save_paths(drives):
    """Yield each save's path, relative name and whether it still awaits its final name."""
    for path in sorted(pathlib.Path(drives, "u").rglob("*")):
        if path.is_file() and not path.name.startswith("port~saves."):
            name = str(path.relative_to(drives))
            yield path, name, SIDE in name or name.endswith(WHOLE)


def saves(drives):
    """Return ({relative path: SHA-1 digest}, list of pending paths) under the run's u drive.
    Pending paths include complete .port-whole files awaiting their final name.
    Skip the runtime's own port~saves files."""
    whole, unfinished = {}, []
    for path, name, pending in save_paths(drives):
        if pending:
            unfinished.append(name)
        else:
            whole[name] = hashlib.sha1(path.read_bytes()).hexdigest()
    return whole, unfinished


def seconds_until_old_enough(drives, now):
    """Return the wait in seconds for the youngest pending file to pass the cleanup threshold,
    allowing two extra seconds. Return zero when no wait is needed."""
    ages = [now - path.stat().st_mtime for path, _, pending in save_paths(drives) if pending]
    return max(0.0, LEFT_SECONDS + 2 - min(ages)) if ages else 0.0


def judge_left(unfinished):
    """Report a fault if any pending save files remain after a normal exit.
    This includes complete files that still await their final names."""
    return ["%d files of a save that was not finished are left" % len(unfinished)] if unfinished else []
