"""Check what run.py keeps from run to run: the game's cache drives, its preferences there, and the saved games.
CacheRuns makes the runs on a kept cache, SavesRuns those with kept saved games."""
import json
import os
import subprocess
import sys

from harness import folders
from tests.common import check, line, refused
from tests.stand_in_links import QUICK_LINK, StandIn

NOTE = "the game's preferences file on z:"          # how a report begins to tell what became of that file


class CacheRuns(StandIn):
    """Runs of the stand-in on the kept cache `host`. As the game does, it writes a map copy on each drive, and its
    preferences on z:."""

    def __init__(self, name):
        StandIn.__init__(self, name, QUICK_LINK)
        self.words += ["--seconds", "3", "--data", self.data, "--cache", "host"]
        self.folder = os.path.join(self.play, "cache", "host")
        self.drive_z = os.path.join(self.folder, "z")
        self.preferences = os.path.join(self.drive_z, folders.CACHE_PREFERENCES)
        self.frozen = os.path.join(self.folder, folders.CACHE_PREFERENCES_KEPT)

    def run(self, name, *more):
        """A run: (what it printed, what it found as it began)."""
        code, text = StandIn.run(self, name, *more)
        assert code == 0, text
        return text, self.seen()

    def dry(self, *more):
        code, text = StandIn.run(self, "dry", "--dry-run", *more)
        assert code == 0, text
        return text

    def write(self, text, path=None):
        """The preferences on z:, or another file, with this text."""
        path = path or self.preferences
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, "w") as f:
            f.write(text)

    def hold(self, pid):
        """Take the cache's lock, write pid into it as its holder and return the lock's path."""
        lock = folders.cache_lock(self.folder)
        with open(os.path.join(lock, "pid"), "w") as f:
            f.write("%d\n" % pid)
        return lock


def told(text, note):
    """Whether the report includes this note about preferences. None means it must omit the subject."""
    return NOTE not in text if note is None else "%s %s" % (NOTE, note) in text


@check
def cache_in_a_dry_run():
    """A dry run shows where --cache NAME puts drives z: and n: without creating them.
    The name must be valid for a single folder."""
    r = CacheRuns("cache-dry")
    text = r.dry()
    env = line(text, "run environment: ")
    for letter in "zn":
        assert "HALO2_PORT_DRIVE_%s=%s" % (letter.upper(), os.path.join(r.folder, letter)) in env, env
    settings = json.loads(line(text, "settings: "))
    assert settings["cache"] == "host" and settings["cache_preferences"] == "kept", settings
    assert not os.path.exists(os.path.join(r.play, "cache")), "a dry run made the cache"
    for bad in ("a/b", "..", "x y", ""):
        refused(["--name", "bad", "--dry-run", "--out", r.play, "--cache", bad])


@check
def cache_kept_from_run_to_run():
    """A second run finds what the first left on both drives, and the lock is given back after each."""
    r = CacheRuns("cache-kept")
    for name, on_n, on_z in (("first", [], []), ("second", ["cache000.map"], ["cache001.map", "preferences.dat"])):
        text, seen = r.run(name)
        assert seen["cache"] == [r.drive_z, os.path.join(r.folder, "n")], seen
        assert seen["keeps"] == "1", "the game's start would copy the menu's map again"
        assert (seen["cached"], seen["cached z"]) == (on_n, on_z), (name, seen)
        assert "the cache drives z: and n: kept in build/play/cache/host" in text and told(text, None), text
        assert os.path.exists(r.preferences) and not os.path.exists(r.folder + ".lock"), name


@check
def cache_cleaned():
    """--clean deletes the kept drives and leaves the reports. It skips caches another live process holds."""
    r = CacheRuns("cache-clean")
    r.run("one")
    assert folders.clean(r.play) >= 1 and not os.path.exists(os.path.join(r.play, "cache"))
    assert os.path.exists(os.path.join(r.play, "one", "report.txt"))


@check
def cache_locked():
    """A run leaves a live process's cache untouched. It can take over a lock whose owner has exited."""
    r = CacheRuns("cache-lock")
    r.write("the holder's")
    lock, holder = r.hold(os.getppid()), "in use by process %d" % os.getppid()
    try:
        folders.cache_lock(r.folder)
        raise AssertionError("a cache held by a live process was taken")
    except SystemExit as e:
        assert holder in str(e), e
    refused(["--name", "late", "--forget-preferences"] + r.words, holder)
    assert os.path.exists(r.preferences), "a refused run deleted the holder's preferences file"
    folders.release_lock(lock)
    gone = subprocess.Popen([sys.executable, "-c", "pass"])
    gone.wait()
    assert r.hold(gone.pid) == folders.cache_lock(r.folder) == lock
    folders.release_lock(lock)
    assert not os.path.exists(lock)


@check
def preferences_forgotten():
    """--forget-preferences deletes only the preferences file. The map copies are still there at launch.
    A dry run reports the deletion without carrying it out."""
    r = CacheRuns("cache-forget")
    r.run("one")
    settings = json.loads(line(r.dry("--forget-preferences"), "settings: "))
    assert settings["cache_preferences"] == "deleted before the run"
    assert os.path.exists(r.preferences), "a dry run deleted the preferences file"
    text, seen = r.run("two", "--forget-preferences")
    assert told(text, "deleted before the run (1 file)") and seen["cached z"] == ["cache001.map"], (text, seen)
    refused(["--name", "dry", "--dry-run", "--out", r.play, "--forget-preferences"],
            "--forget-preferences goes with --cache")


@check
def preferences_of_any_letter_case():
    """The file is found under a name in capitals too; a folder of that name is not it."""
    r = CacheRuns("cache-names")
    r.write("a copy", os.path.join(r.drive_z, "cache001.map"))
    r.write("made up", os.path.join(r.drive_z, "Preferences.DAT"))
    assert folders.forget_preferences(r.folder) == 1 and os.listdir(r.drive_z) == ["cache001.map"]
    os.mkdir(r.preferences)
    assert folders.forget_preferences(r.folder) == 0 and os.path.isdir(r.preferences)
    assert folders.forget_preferences(os.path.join(r.play, "cache", "none")) == 0


@check
def preferences_frozen():
    """The first run with --freeze-preferences that finds preferences saves them. Each later run with the option
    restores that copy before launch. The map copies stay.
    QUICK_LINK writes "y" to the live preferences file on each run. The saved copy stays "first"."""
    r = CacheRuns("cache-freeze")
    r.write("a copy", os.path.join(r.drive_z, "cache001.map"))
    r.write("first")
    freeze, back = ["--freeze-preferences"], "put back as an earlier run saved it (5 bytes)"
    for name, more, found, note in (("one", freeze, "first", "saved for later runs to begin from (5 bytes)"),
                                    ("two", [], "y", None), ("three", freeze, "first", back),
                                    ("four", freeze, "first", back)):
        text, seen = r.run(name, *more)
        assert seen["preferences"] == found and seen["cached z"] == ["cache001.map", "preferences.dat"], (name, seen)
        assert told(text, note and note + ": --freeze-preferences"), (name, text)
        assert "then deletes its map copies" not in text, (name, text)
        assert r.read(r.frozen) == "first" and r.read(r.preferences) == "y", name


@check
def preferences_frozen_when():
    """A dry run saves nothing and puts nothing back; the option needs --cache, and excludes --forget-preferences."""
    r = CacheRuns("cache-freeze-dry")
    r.write("y")
    settings = json.loads(line(r.dry("--freeze-preferences"), "settings: "))
    assert settings["cache_preferences"] == "put back as saved, or saved now"
    assert not os.path.exists(r.frozen) and r.read(r.preferences) == "y", "a dry run froze the file"
    dry = ["--name", "dry", "--dry-run"]
    refused(dry + ["--out", r.play, "--freeze-preferences"], "--freeze-preferences goes with --cache")
    refused(dry + r.words + ["--freeze-preferences", "--forget-preferences"], "one or the other")


@check
def preferences_put_back():
    """Checks how freeze_preferences restores saved preferences to drive z:. It preserves the spelling of an
    existing filename and uses preferences.dat if the file is missing. With no file to save, it makes no copy."""
    r = CacheRuns("cache-put-back")
    assert folders.freeze_preferences(r.folder) == ("none", 0) and not os.path.exists(r.frozen)
    r.write("saved", r.frozen)
    assert folders.freeze_preferences(r.folder) == ("put back", 5) and r.read(r.preferences) == "saved"
    capitals = os.path.join(r.drive_z, "Preferences.DAT")
    os.rename(r.preferences, capitals)
    r.write("again", r.frozen)
    assert folders.freeze_preferences(r.folder) == ("put back", 5)
    assert os.listdir(r.drive_z) == ["Preferences.DAT"] and r.read(capitals) == "again"


# The stand-in prints the counter in the saved game, then increments it.
# Like link.py, it deletes drive u: only if it created the drive itself.
SAVES_LINK = r'''
import os, shutil, sys
root = sys.argv[sys.argv.index("--port-root") + 1]
u = os.path.join(root, "u")
made = not os.path.isdir(u)
os.makedirs(os.path.join(u, "00000001"), exist_ok=True)
path = os.path.join(u, "00000001", "made-up.bin")
n = int(open(path).read()) if os.path.exists(path) else 0
print("found", n)
open(path, "w").write(str(n + 1))
if made:
    shutil.rmtree(u)
'''


class SavesRuns(StandIn):
    """Runs of that stand-in, the first of which has kept its saved game as `first`."""

    def __init__(self, name):
        StandIn.__init__(self, name, SAVES_LINK)
        self.words += ["--no-data", "--seconds", "1"]
        self.kept = os.path.join(self.play, "saves", "first", "u", "00000001", "made-up.bin")
        self.run("begins", "--keep-saves", "first")

    def run(self, name, *more):
        StandIn.run(self, name, *more)
        assert not os.path.exists(self.file(name, "root")), "the scratch root was left"


@check
def saves_kept():
    """Each --saves-from run gets its own copy of the saves kept by --keep-saves. --clean deletes the originals.
    The checks also cover a missing set of saves and invalid folder names."""
    r = SavesRuns("saves")
    assert r.read(r.kept) == "1"
    for name in ("two", "three"):
        r.run(name, "--saves-from", "first")
        assert "found 1" in r.read(r.file(name, "link.out")), name
    assert r.read(r.kept) == "1", "a run that begins from kept saves changed them"
    for bad in (["--saves-from", "none"], ["--saves-from", "../x"], ["--keep-saves", "a/b"]):
        refused(["--name", "bad", *r.words, *bad])
    assert folders.clean(r.play) and not os.path.exists(os.path.join(r.play, "saves"))


@check
def saves_with_a_kept_cache():
    """A run from kept saves deletes a kept cache's preferences first unless --freeze-preferences is given, so that
    the profile list opens on its first entry."""
    r = SavesRuns("saves-cache")
    preferences = os.path.join(r.play, "cache", "c", "z", "preferences.dat")
    os.makedirs(os.path.dirname(preferences))
    for more, there in ((["--saves-from", "first"], False), ([], True),
                        (["--saves-from", "first", "--freeze-preferences"], True)):
        with open(preferences, "w") as f:
            f.write("made up")
        r.run("cached", "--cache", "c", *more)
        assert os.path.exists(preferences) == there, more
