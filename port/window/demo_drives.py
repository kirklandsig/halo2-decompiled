"""port/window/demo_drives.py: the console's writable drives, kept between two runs of demo.py (docs/demo.md,
"Kept between runs"): what is in their folder, and whether a run or a game still uses it."""

import os
import pathlib
import re

ROOT = pathlib.Path(__file__).resolve().parents[2]
# Keep profiles, settings, campaign saves and the cache between runs.
# demo.py locks the folder to prevent concurrent writes. A game can outlive
# demo.py and its lock, so games_on also checks for running games.
KEPT_DRIVES = ROOT / "build" / "port" / "window-drives"
ROOT_SETTING = "HALO2_PORT_ROOT"
STAT_BLOCK_BYTES = 512          # st_blocks counts disk space in these units.
GAME_IMAGE_RE = re.compile(r"^image(?:-[\w-]+)?\.(?:elf|exe)$")


def drives_summary(path):
    """Return (drive count, file count, total size, disk space used) or
    None if path cannot be listed. Each subdirectory counts as a drive
    unless it is a symbolic link.
    Both sizes are in bytes. Sparse cache files can use less than their size."""
    try:
        entries = sorted(pathlib.Path(path).iterdir())
    except OSError:
        return None
    drives = files = size = disk = 0
    for entry in entries:
        if entry.is_symlink() or not entry.is_dir():
            continue
        drives += 1
        for folder, _, names in os.walk(str(entry)):
            for name in names:
                try:
                    st = os.lstat(os.path.join(folder, name))
                except OSError:
                    continue
                files += 1
                size += st.st_size
                disk += getattr(st, "st_blocks", 0) * STAT_BLOCK_BYTES
    return drives, files, size, disk


def size_text(count):
    """a count of bytes in a person's words"""
    for unit, size in (("GB", 1 << 30), ("MB", 1 << 20), ("KB", 1 << 10)):
        if count >= size:
            return "%.1f %s" % (count / size, unit)
    return "%d bytes" % count


def drives_text(summary):
    """the drives' summary (drives_summary) in words"""
    if summary is None or not summary[1]:
        return "none yet: a blank console, which this run fills"
    drives, files, size, disk = summary
    return "%d drive%s, %d file%s: %s on disk (%s in size; the game's cache partitions are sparse)" % (
        drives, "" if drives == 1 else "s", files, "" if files == 1 else "s", size_text(disk), size_text(size))


def processes_text(pids):
    """process ids in words"""
    return "process%s %s" % ("" if len(pids) == 1 else "es", ", ".join(str(pid) for pid in pids))


def hold_drives(path):
    """Try to lock the drives folder without waiting.
    Keep the returned descriptor open for the duration of the run.
    Return None if locking fails or -1 if fcntl is unavailable."""
    try:
        import fcntl
    except ImportError:
        return -1
    fd = os.open(str(path), os.O_RDONLY)
    try:
        fcntl.flock(fd, fcntl.LOCK_EX | fcntl.LOCK_NB)
    except OSError:
        os.close(fd)
        return None
    return fd


def drives_in_use(path):
    """whether another run holds the lock on the folder now, or a game still
    runs on it (for the dry run: the lock taken and let go at once)"""
    if not os.path.isdir(str(path)):
        return False
    fd = hold_drives(path)
    if fd is None:
        return True
    if fd >= 0:
        os.close(fd)
    return bool(games_on(path))


def games_on(path):
    """Return the process IDs of games using the drives in path.
    Match HALO2_PORT_ROOT, translating Wine's Z: paths, then check for a
    game image among the executable and mapped files. Wine's helpers can
    inherit the same root and outlive the game."""
    real = os.path.realpath(str(path))
    prefix = os.fsencode(ROOT_SETTING + "=")
    found = []
    try:
        entries = [int(name) for name in os.listdir("/proc") if name.isdigit()]
    except OSError:
        return found
    for pid in sorted(entries):
        try:
            with open("/proc/%d/environ" % pid, "rb") as f:
                values = [word[len(prefix):] for word in f.read().split(b"\0") if word.startswith(prefix)]
            if not values:
                continue
            value = os.fsdecode(values[0])
            if value[:2].upper() == "Z:":
                value = value[2:].replace("\\", "/")
            if not value.startswith("/") or os.path.realpath(value) != real:
                continue
            files = [os.readlink("/proc/%d/exe" % pid)]
            with open("/proc/%d/maps" % pid) as f:
                for line in f:
                    fields = line.split(None, 5)  # The optional file name can contain spaces.
                    if len(fields) == 6:
                        files.append(fields[5].rstrip("\n"))
        except (OSError, ValueError):
            continue
        if any(GAME_IMAGE_RE.match(os.path.basename(name)) for name in files):
            found.append(pid)
    return found


def drives_shown(drives):
    """The drives' folder as demo.py names it: from the tree's top, where it lies in the tree."""
    return os.path.relpath(str(drives), str(ROOT)) if str(drives).startswith(str(ROOT) + os.sep) else str(drives)


def drives_said(args, drives, before):
    """Describe the drives for this run. drives=None means a fresh console.
    before is the drives_summary taken before the run starts."""
    if drives is None:
        return "fresh: a blank console in the link's run folder, emptied after the run (--fresh)"
    return "kept between runs in %s (%s)%s: the profile, settings, saved games and the game's cache stay for the next " \
        "run (--fresh for a blank console%s)" % (
            drives_shown(drives), drives_text(before),
            "; in use by another run now, so a run would stop here" if args.dry_run and drives_in_use(drives) else "",
            "" if args.root else ", --root DIR for another folder")
