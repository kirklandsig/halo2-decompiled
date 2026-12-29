"""Manage run locks, cache drives, preferences and saved games under build/play.
Start with Held for the locks a run needs and clean for what cleanup removes."""
import contextlib
import fcntl
import json
import os
import shutil
import struct

from harness import PLAY_OUT, ROOT
from harness.script_copy import DIFFICULTIES, DIFFICULTY_DEFAULT

# the game's copies of the maps on both, and on z: its preferences and fonts (src/maps/cache_file_cleanup.cpp)
CACHE_DRIVES = ("z", "n")
SAVES_DRIVES = ("u", "t")   # the player's profile, with the campaign's state once the player has saved and quit
LOCKS = "locks"
CACHE_PREFERENCES, CACHE_PREFERENCES_KEPT = "preferences.dat", "preferences.kept"
# the preferences file's size, and the place of the campaign difficulty chosen last (s_global_preferences,
# include/saves/saved_preferences.h)
PREFERENCES_SIZE, PREFERENCES_DIFFICULTY = 0x1fc, 0x174


# ---- locks: a folder made by one process at a time, with that one's number in it


@contextlib.contextmanager
def alone_with(lock):
    """Keeps every other process from taking, asking for or giving back a lock beside this one meanwhile. Without it a
    second process could find the new lock before the number is in it and take it for one that nobody holds."""
    folder = os.open(os.path.dirname(lock), os.O_RDONLY)
    try:
        fcntl.flock(folder, fcntl.LOCK_EX)
        yield
    finally:
        os.close(folder)


def lock_holder(lock):
    """The number of the process that holds a lock, if it is alive and not this one; else None."""
    if not os.path.isdir(os.path.dirname(lock)):
        return None
    with alone_with(lock):
        return number_in(lock)


def number_in(lock):
    """The number in the lock's folder if it is that of a live process other than this one, else None. Call it only inside
    "with alone_with(lock)"."""
    try:
        with open(os.path.join(lock, "pid")) as f:
            pid = int(f.read().strip() or 0)
    except (OSError, ValueError):
        return None
    if pid <= 0 or pid == os.getpid():
        return None
    try:
        os.kill(pid, 0)
    except ProcessLookupError:
        return None
    except PermissionError:
        pass
    return pid


def take_lock(lock, refusal):
    """Acquire the lock directory and return its path. Take over a stale lock or this process's own.
    If another process holds it, raise SystemExit with its PID substituted for %d in refusal."""
    os.makedirs(os.path.dirname(lock), exist_ok=True)
    with alone_with(lock):
        pid = number_in(lock)
        if pid is not None:
            raise SystemExit("run.py: " + refusal % pid)
        shutil.rmtree(lock, ignore_errors=True)
        try:
            os.mkdir(lock)
            with open(os.path.join(lock, "pid"), "w") as f:
                f.write("%d\n" % os.getpid())
        except OSError as e:
            raise SystemExit("run.py: the lock %s cannot be taken: %s" % (lock, e.strerror))
    return lock


def cache_lock(folder):
    """Take a kept cache's lock and return its path so runs can avoid sharing a cache.
    Refuse the lock if its PID identifies another live process."""
    return take_lock(folder + ".lock",
                     "--cache %s is in use by process %%d; two runs at once need caches of their own" %
                     os.path.basename(folder))


def release_lock(lock):
    """Gives a lock back (None: nothing)."""
    if lock and os.path.isdir(os.path.dirname(lock)):
        with alone_with(lock):
            shutil.rmtree(lock, ignore_errors=True)


def run_lock_paths(out_root, name, tag):
    """Return the lock paths for the run name and tag. The name identifies the run's output folder.
    The tag identifies link.py's build/port/TAG folder."""
    return tuple(os.path.join(out_root, LOCKS, "%s-%s.lock" % pair) for pair in (("name", name), ("tag", tag)))


def run_locks(out_root, name, tag):
    """Take the run name and build tag locks and return their paths.
    Release the name lock if the tag lock is refused."""
    name_lock, tag_lock = run_lock_paths(out_root, name, tag)
    take_lock(name_lock,
              "--name %s is in use by process %%d (a run going now); two runs at once need names of their own" % name)
    try:
        take_lock(tag_lock, "--tag %s is in use by process %%d (a run going now); two runs at once need tags of their "
                  "own (each shares link.py's folder build/port/TAG)" % tag)
    except SystemExit:
        release_lock(name_lock)
        raise
    return [name_lock, tag_lock]


def run_is_live(out_root, name):
    """Whether another process has a run of that name going now."""
    return lock_holder(run_lock_paths(out_root, name, "")[0]) is not None


class Held:
    """The locks of one run, given back however it ends."""

    def __init__(self, out_root, name, tag, cache):
        self.run_lock_args = out_root, name, tag
        self.cache, self.locks = cache, []

    def __enter__(self):
        self.locks = run_locks(*self.run_lock_args)
        if self.cache:
            try:
                self.locks.append(cache_lock(self.cache))
            except SystemExit:
                self.__exit__()
                raise
        return self

    def __exit__(self, *exc):
        for lock in self.locks:
            release_lock(lock)
        return False


# ---- the cache drives, and the game's preferences


def cache_folder(args):
    """--cache NAME's folder, or None."""
    return os.path.join(args.out, "cache", args.cache) if args.cache else None


def usable_preferences(path):
    """Return True for a regular preferences file that is not a symbolic link."""
    return os.path.isfile(path) and not os.path.islink(path)


def kept_preferences(folder):
    """The preferences files on a kept cache's z:, their name in any letter case, without links."""
    z = os.path.join(folder, "z")
    paths = [os.path.join(z, name) for name in sorted(os.listdir(z))
             if name.lower() == CACHE_PREFERENCES] if os.path.isdir(z) else []
    return [path for path in paths if usable_preferences(path)]


def remembered_difficulty(args):
    """Estimate the difficulty row the menu opens on without checking the signature or version.
    Use the default when preferences are absent,
    discarded or the wrong size. With frozen preferences, read the saved copy first."""
    folder = cache_folder(args)
    if not folder or args.forget_preferences or args.saves_from and not args.freeze_preferences:
        return DIFFICULTY_DEFAULT
    saved = os.path.join(folder, CACHE_PREFERENCES_KEPT)
    files = ([saved] if args.freeze_preferences and usable_preferences(saved) else []) + kept_preferences(folder)
    if not files:
        return DIFFICULTY_DEFAULT
    with open(files[0], "rb") as f:
        data = f.read(PREFERENCES_SIZE + 1)
    if len(data) != PREFERENCES_SIZE:
        return DIFFICULTY_DEFAULT
    difficulty, = struct.unpack_from("<i", data, PREFERENCES_DIFFICULTY)
    return max(0, min(len(DIFFICULTIES) - 1, difficulty))


def forget_preferences(folder):
    """Delete the live preferences files and return their count. The game recreates the file at startup.
    Without the stored language and version, the game clears cached maps at startup (src/maps/map_cache_startup.cpp)."""
    files = kept_preferences(folder)
    for path in files:
        os.unlink(path)
    return len(files)


def freeze_preferences(folder):
    """Restore the saved preferences to drive z, or save the live file if no copy exists.
    Return ("put back", bytes), ("saved", bytes) or ("none", 0).
    A file from a run that started a game includes the language and version needed to keep cached maps."""
    saved, live = os.path.join(folder, CACHE_PREFERENCES_KEPT), kept_preferences(folder)
    if usable_preferences(saved):
        target = live[0] if live else os.path.join(folder, "z", CACHE_PREFERENCES)
        os.makedirs(os.path.dirname(target), exist_ok=True)
        shutil.copyfile(saved, target + ".new")
        os.replace(target + ".new", target)
        return "put back", os.path.getsize(target)
    if not live:
        return "none", 0
    shutil.copyfile(live[0], saved)
    return "saved", os.path.getsize(saved)


# ---- saved games


def saves_folder(args, name):
    """The kept saved games' folder of that name."""
    return os.path.join(args.out, "saves", name)


def copy_saves(source, target):
    """Copies the saved games' drives found under source to target, in place of any there: how many files."""
    files = 0
    for letter in SAVES_DRIVES:
        source_drive, target_drive = os.path.join(source, letter), os.path.join(target, letter)
        if os.path.isdir(source_drive):
            if os.path.isdir(target_drive):
                shutil.rmtree(target_drive)
            shutil.copytree(source_drive, target_drive)
            files += sum(len(names) for _, _, names in os.walk(target_drive))
    return files


# ---- the clean-up


def clean(out_root=PLAY_OUT):
    """Remove saved games, floor grids, unlocked caches, frames and scratch roots.
    Keep live runs' folders. A finished run's build tag may be in use under another name.
    Keep reports, traces and logs. Return the number of files and directories counted as removed."""
    if not os.path.isdir(out_root):
        return 0
    gone = clean_caches(os.path.join(out_root, "cache")) + sum(remove(os.path.join(out_root, name))
                                                               for name in ("saves", "grids"))
    for name in sorted(os.listdir(out_root)):
        folder = os.path.join(out_root, name)
        if not os.path.isdir(folder) or name in ("cache", LOCKS):
            continue
        if run_is_live(out_root, name):
            print("run.py: --clean: the run %s is going now; its frames and scratch root kept" % name)
            continue
        gone += sum(remove(os.path.join(folder, part)) for part in ("frames", "root"))
        try:
            with open(os.path.join(folder, "settings.json")) as f:
                tag = json.load(f).get("tag")
        except OSError:
            continue
        if not tag:
            continue
        _, tag_lock = run_lock_paths(out_root, name, tag)
        # Keep a new run from taking the tag between the check and the last deletion.
        os.makedirs(os.path.join(out_root, LOCKS), exist_ok=True)
        with alone_with(tag_lock):
            if number_in(tag_lock) is None:
                gone += sum(remove(os.path.join(ROOT, "build", "port", tag, "run", part))
                            for part in ("frame.bmp", "frame.bmp.txt", "root"))
    return gone


def remove(path):
    """Deletes a folder or a file: 1, or 0 where there is none."""
    if os.path.isdir(path):
        shutil.rmtree(path)
    elif os.path.exists(path):
        os.unlink(path)
    else:
        return 0
    return 1


def clean_caches(caches):
    """Delete caches that no other live process holds. Return the number of cache folders removed."""
    gone = live = 0
    for name in sorted(os.listdir(caches)) if os.path.isdir(caches) else ():
        path = os.path.join(caches, name)
        if name.endswith(".lock") or not os.path.isdir(path) or os.path.islink(path):
            continue
        if lock_holder(path + ".lock") is not None:
            live += 1
            print("run.py: --clean: the cache %s is in use by a run going now; kept" % name)
        else:
            gone += remove(path)
    if not live:
        shutil.rmtree(caches, ignore_errors=True)
    return gone
