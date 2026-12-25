"""What runs keep between them under build/play: the locks, the game's cache drives with its preferences, the saved
games; and the clean-up."""
import json
import os
import shutil
import struct

from harness import PLAY_OUT, ROOT
from harness.script_copy import DIFFICULTY_DEFAULT

# the game's copies of the maps on both, and on z: its preferences and fonts (src/cache_file_cleanup.cpp)
CACHE_DRIVES = ("z", "n")
SAVES_DRIVES = ("u", "t")   # the player's profile, with the campaign's state once the player has saved and quit
LOCKS = "locks"
CACHE_PREFERENCES, CACHE_PREFERENCES_KEPT = "preferences.dat", "preferences.kept"
# the preferences file's size, and the place of the campaign difficulty chosen last (s_global_preferences,
# include/saved_preferences.h)
PREFERENCES_SIZE, PREFERENCES_DIFFICULTY = 0x1fc, 0x174


# ---- locks: a folder made by one process at a time, with that one's number in it


def lock_holder(lock):
    """The number of the process that holds a lock, if it is alive and not this one; else None."""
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
    """Takes a lock, one left by a process that is gone too: its path. SystemExit with refusal, a text with one %d for
    the holder's number, where another one holds it."""
    os.makedirs(os.path.dirname(lock), exist_ok=True)
    for _ in range(2):
        try:
            os.mkdir(lock)
        except FileExistsError:
            pid = lock_holder(lock)
            if pid is not None:
                raise SystemExit("run.py: " + refusal % pid)
            shutil.rmtree(lock, ignore_errors=True)
            continue
        with open(os.path.join(lock, "pid"), "w") as f:
            f.write("%d\n" % os.getpid())
        return lock
    raise SystemExit("run.py: the lock %s cannot be taken" % lock)


def cache_lock(folder):
    """Takes a kept cache's lock: no two runs use one cache at once."""
    return take_lock(folder + ".lock",
                     "--cache %s is in use by process %%d; two runs at once need caches of their own" %
                     os.path.basename(folder))


def cache_unlock(lock):
    """Gives a lock back (None: nothing)."""
    if lock:
        shutil.rmtree(lock, ignore_errors=True)


def run_lock_paths(out_root, name, tag):
    """The two locks a run takes, its name's and its tag's: two runs with one name share its folder, and two
    with one tag link.py's."""
    return tuple(os.path.join(out_root, LOCKS, "%s-%s.lock" % pair) for pair in (("name", name), ("tag", tag)))


def run_locks(out_root, name, tag):
    """Takes both, or neither."""
    name_lock, tag_lock = run_lock_paths(out_root, name, tag)
    take_lock(name_lock,
              "--name %s is in use by process %%d (a run going now); two runs at once need names of their own" % name)
    try:
        take_lock(tag_lock, "--tag %s is in use by process %%d (a run going now); two runs at once need tags of their "
                  "own (each shares link.py's folder build/port/TAG)" % tag)
    except SystemExit:
        cache_unlock(name_lock)
        raise
    return [name_lock, tag_lock]


def run_is_live(out_root, name):
    """Whether a run of that name is going now."""
    return lock_holder(run_lock_paths(out_root, name, "")[0]) is not None


class Held:
    """The locks of one run, given back however it ends."""

    def __init__(self, out_root, name, tag, cache):
        self.words, self.cache, self.locks = (out_root, name, tag), cache, []

    def __enter__(self):
        self.locks = run_locks(*self.words)
        if self.cache:
            try:
                self.locks.append(cache_lock(self.cache))
            except SystemExit:
                self.__exit__()
                raise
        return self

    def __exit__(self, *exc):
        for lock in self.locks:
            cache_unlock(lock)
        return False


# ---- the cache drives, and the game's preferences


def cache_folder(args):
    """--cache NAME's folder, or None."""
    return os.path.join(args.out, "cache", args.cache) if args.cache else None


def kept_preferences(folder):
    """The preferences files on a kept cache's z:, their name in any letter case, without links."""
    z = os.path.join(folder, "z")
    paths = [os.path.join(z, name) for name in sorted(os.listdir(z))
             if name.lower() == CACHE_PREFERENCES] if os.path.isdir(z) else []
    return [path for path in paths if os.path.isfile(path) and not os.path.islink(path)]


def remembered_difficulty(args):
    """The difficulty screen's entry that a run of these options opens on: the one its kept cache remembers, or the
    game's default where it begins with no preferences, or with a file that the game would not take."""
    folder = cache_folder(args)
    if not folder or args.forget_preferences or args.saves_from and not args.freeze_preferences:
        return DIFFICULTY_DEFAULT
    saved = os.path.join(folder, CACHE_PREFERENCES_KEPT)
    files = ([saved] if args.freeze_preferences and os.path.isfile(saved) and not os.path.islink(saved)
             else []) + kept_preferences(folder)
    if not files:
        return DIFFICULTY_DEFAULT
    with open(files[0], "rb") as f:
        data = f.read(PREFERENCES_SIZE + 1)
    if len(data) != PREFERENCES_SIZE:
        return DIFFICULTY_DEFAULT
    return max(0, min(3, struct.unpack_from("<i", data, PREFERENCES_DIFFICULTY)[0]))


def forget_preferences(folder):
    """Deletes the game's preferences from a kept cache, and says how many files went. The game writes them again as
    each game starts, so a later run's lobby opens on the last game's type. The map copies go with them: without the
    stored language and version the game's start-up deletes its cache files (src/map_cache_startup.cpp)."""
    files = kept_preferences(folder)
    for path in files:
        os.unlink(path)
    return len(files)


def freeze_preferences(folder):
    """Every run begins from the same preferences, and the map copies stay: puts the saved file back over z:'s, or saves
    z:'s where none is saved yet. As ("put back", bytes), ("saved", bytes) or ("none", 0). The file to save is one that
    a run left after it started a game: the game stores its language and version only then."""
    saved, live = os.path.join(folder, CACHE_PREFERENCES_KEPT), kept_preferences(folder)
    if os.path.isfile(saved) and not os.path.islink(saved):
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
        a, b = os.path.join(source, letter), os.path.join(target, letter)
        if os.path.isdir(a):
            if os.path.isdir(b):
                shutil.rmtree(b)
            shutil.copytree(a, b)
            files += sum(len(names) for _, _, names in os.walk(b))
    return files


# ---- the clean-up


def clean(out_root=PLAY_OUT):
    """Deletes everything that was made from the user's data: the kept frames, scratch roots, cache drives, saved
    games and floor grids, but for those of a run that is going now. Reports, traces and logs stay. How many
    folders and files went."""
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
        gone += sum(remove(os.path.join(ROOT, "build", "port", tag or "-", "run", part))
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
    """The kept cache drives but for those that a run going now holds."""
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
