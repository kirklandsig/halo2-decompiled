"""port/winplay/drives.py: the folders a run's drives are, the saves kept from them, and what is left when a run is over.

The game writes to drives of its own under the run's folder: its cache of the maps, its saved games and the player's profile.
They hold copies of the user's data, so they are deleted when a run ends. The user's own files are only read; their counts,
sizes and times are taken before a run and after it to show that."""

import os
import shutil

from winplay.paths import OUT

SAVES_DRIVES = ("u", "t")       # the drives a player's profile and its saved games are on
SAVES_FOLDER = "saves"          # build/winplay/saves/NAME: the profiles that --keep-saves kept
SCRATCH_FOLDERS = ("frames", "root", "live", "work")    # what --clean deletes of a run


def files_of(folder):
    """Every file under FOLDER."""
    return [os.path.join(base, name) for base, _, names in os.walk(folder) for name in names]


def saves_folder(out, name):
    """Where --keep-saves keeps the profiles under NAME (copied by port/play's copy_saves)."""
    return os.path.join(out, SAVES_FOLDER, name)


# ---- what a run may not change, and what it left

def file_state(path):
    """A file's size and change time, or None. Nothing it holds is read."""
    try:
        st = os.stat(path)
    except OSError:
        return None
    return st.st_size, st.st_mtime_ns


def data_state(folder):
    """(a folder's file count, bytes, newest change time)"""
    states = [s for s in map(file_state, files_of(folder)) if s]
    return len(states), sum(s[0] for s in states), max([s[1] for s in states], default=0)


def drive_counts(root):
    """The files and bytes on each of a run's writable drives."""
    rows = []
    for letter in sorted(os.listdir(root)) if os.path.isdir(root) else ():
        folder = os.path.join(root, letter)
        if os.path.isdir(folder):
            files, size, _ = data_state(folder)
            rows.append({"drive": letter, "files": files, "bytes": size})
    return rows


# ---- the drive with the player's executable beside the data

def make_side(side, data, xbe):
    """The d: folder of a run with --xbe-beside: two links, the data's maps folder and the player's executable under its own
    name, so that no byte of either is copied and nothing is written to the data's folder."""
    drop_side(side)
    os.makedirs(side)
    os.symlink(os.path.join(data, "maps"), os.path.join(side, "maps"))
    os.symlink(xbe, os.path.join(side, os.path.basename(xbe)))


def drop_side(side):
    """That folder taken away again: its links, never what they point at, and the empty folder. Whether it was."""
    if os.path.islink(side) or not os.path.isdir(side):
        return False
    for name in os.listdir(side):
        if os.path.islink(os.path.join(side, name)):
            os.unlink(os.path.join(side, name))
    try:
        os.rmdir(side)
    except OSError:
        return False
    return True


def clean(out_root=OUT):
    """Every kept frame, scratch folder and kept save under build/winplay deleted; reports, tables and logs stay, and so does
    the Wine prefix. How many folders."""
    folders, sides = [os.path.join(out_root, SAVES_FOLDER)], 0
    for name in sorted(os.listdir(out_root)) if os.path.isdir(out_root) else ():
        run = os.path.join(out_root, name)
        if os.path.isdir(run) and name != "prefix":
            folders += [os.path.join(run, sub) for sub in SCRATCH_FOLDERS]
            sides += drop_side(os.path.join(run, "side"))
    folders = [f for f in folders if os.path.isdir(f)]
    for folder in folders:
        shutil.rmtree(folder)
    return len(folders) + sides
