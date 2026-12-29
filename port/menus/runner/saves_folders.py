"""The folders of the player's saves that a script's --saves options name, and the count of the saves in a run's."""
import os
import shutil

from runner import MENUS_OUT
from runner.screens import state_at
from saves import harm, saves_in

# Saves kept from one run to the next: a script's --saves NAME gives its run the two drives the game keeps saves on (u:
# and t:) in build/menus/saves/NAME (build/menus/windows/saves/NAME-windows for Windows). --saves-new NAME begins
# with them empty. So a path that changes settings is followed by one that starts the game again on what it saved.
# --saves-harm KIND beside --saves NAME gives the run a copy in NAME-KIND. KIND selects what happens to the save
# whose folder sorts last by name (HARMS in saves.py). "twin" makes a second intact copy. Other kinds damage the save.
SAVES = "saves"
SAVES_DRIVES = ("u", "t")
# The saves on the run's writable drives: port/runtime keeps each save (a profile, a game variant) in a folder of its
# own on a drive folder of the scratch root, with the save's name in a file of this name (port/runtime/save_folders.h),
# so the runner counts those folders once a second: making a profile adds one and deleting it takes one away. Only the
# count is kept, never a name or a file's contents.
SAVE_NAME_FILE = "savename.port"


def count_saves(root):
    """The save folders under a scratch root (ROOT/drive/folder holding the runtime's save name file); None when the
    root is not there."""
    if not root or not os.path.isdir(root):
        return None
    n = 0
    try:
        drives = os.listdir(root)
    except OSError:
        return None
    for drive in drives:
        folder = os.path.join(root, drive)
        if not os.path.isdir(folder):
            continue
        try:
            names = os.listdir(folder)
        except OSError:
            continue
        for name in names:
            if os.path.isfile(os.path.join(folder, name, SAVE_NAME_FILE)):
                n += 1
    return n


def saves_at(saves, second):
    """The save count read last at or before SECOND (None before the first)."""
    row = state_at(saves or (), second)
    return row[1] if row is not None else None


def saves_folder(own, program="", out=None):
    """Return the folder of a script's kept saves, or None if its settings OWN name none.
    OUT is the folder of the tables, MENUS_OUT by default. PROGRAM is the ending of the folder's name: "" for the
    Linux program, "-windows" for the Windows one. Each keeps its own saves, so that both can play the paths at once."""
    name = (own.get("--saves") or own.get("--saves-new") or [None])[-1]
    harm = "-" + own["--saves-harm"][-1] if "--saves-harm" in own else ""
    return name and os.path.join(out or MENUS_OUT, SAVES, name + harm + program)


def ready_saves(own, folder, program="", out=None):
    """Prepare FOLDER for the run. Delete it first for --saves-new and --saves-harm.
    Start empty for --saves-new. For --saves-harm, copy the saves and apply the requested change.
    Otherwise keep the saves as the last run leaves them."""
    if "--saves-new" in own or "--saves-harm" in own:
        shutil.rmtree(folder, ignore_errors=True)
    if "--saves-harm" in own:
        source = saves_folder({"--saves": own["--saves"]}, program, out)
        if not saves_in(source):
            raise SystemExit("menus/run.py: no saves to damage in %s: play the path that makes them first" % source)
        harm(source, folder, own["--saves-harm"][-1])
    for letter in SAVES_DRIVES:
        os.makedirs(os.path.join(folder, letter), exist_ok=True)


def saves_env(folder, named=os.path.abspath):
    """Return the environment settings, as NAME=value words, that put the saves' drives in FOLDER.
    NAMED is a function that turns a host path into the path that the program uses for it."""
    return ["HALO2_PORT_DRIVE_%s=%s" % (letter.upper(), named(os.path.join(folder, letter))) for letter in SAVES_DRIVES]
