"""port/winplay/drives.py: manage a run's temporary drives and the saves kept between runs.

The run's writable drives hold copies of maps, saved games and the player's profile. run.py removes these
drives after the run. driven.py can keep them with --keep-root. When given a data folder, run.py compares
its file count, total size and most recent modification time before and after the run."""

import os
import shutil

from winplay.paths import OUT

SAVES_DRIVES = ("u", "t")       # the drives a player's profile and its saved games are on
SAVES_FOLDER = "saves"          # build/winplay/saves/NAME: the profiles that --keep-saves kept
SCRATCH_FOLDERS = ("frames", "root", "live", "work")    # --clean handles the side folder separately


def files_of(folder):
    """Every file under FOLDER."""
    return [os.path.join(base, name) for base, _, names in os.walk(folder) for name in names]


def saves_folder(out, name):
    """Where --keep-saves keeps the profiles under NAME (copied by port/play's copy_saves)."""
    return os.path.join(out, SAVES_FOLDER, name)


# ---- what a run may not change, and what it left

def file_state(path):
    """Return (size in bytes, modification time in nanoseconds) without reading the contents, or None on error."""
    try:
        st = os.stat(path)
    except OSError:
        return None
    return st.st_size, st.st_mtime_ns


def data_state(folder):
    """File count, total bytes and newest modification time for files that could be checked."""
    states = [s for s in map(file_state, files_of(folder)) if s]
    return len(states), sum(size for size, _ in states), max([changed for _, changed in states], default=0)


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
    """Build drive d: for --xbe-beside with links to the maps folder and the player's executable.
    Remove existing links in SIDE first. Neither file nor folder is copied or the data folder written to."""
    drop_side(side)
    os.makedirs(side)
    os.symlink(os.path.join(data, "maps"), os.path.join(side, "maps"))
    os.symlink(xbe, os.path.join(side, os.path.basename(xbe)))


def drop_side(side):
    """Remove the links in SIDE without following them. Return True if the folder itself is then removed."""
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
    """Delete kept frames, scratch folders and saves under OUT_ROOT. Return the number of folders removed.
    Keep reports, tables, logs and the Wine prefix."""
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
