"""The folders of the player's saves that a script's --saves options name, and the count of the saves in a run's."""
import os
import shutil

from runner import MENUS_OUT
from saves import harm, saves_in

# Saves kept from one run to the next: a script's --saves NAME gives its run the two drives the game keeps saves on (u:
# and t:) in build/menus/saves/NAME (build/menus/windows/saves/NAME-windows for Windows). --saves-new NAME begins
# with them empty. So a path that changes settings is followed by one that starts the game again on what it saved.
# --saves-harm KIND beside --saves NAME: the run gets a copy of them in NAME-KIND, with the save in the last folder by
# name damaged (saves.py's HARMS). --saves-given NAME: no path makes the saves in NAME, a player's own or port/play's
# (its --keep-saves) were laid there; both programs' runs get a fresh copy of them, in NAME-given.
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
    found = None
    for at, n in saves or ():
        if at <= second:
            found = n
        else:
            break
    return found


def saves_folder(own, program="", out=None):
    """The folder of a script's kept saves (its settings OWN), or None, with the tables in OUT; each PROGRAM keeps its
    own, so that both can play the paths at once."""
    name = (own.get("--saves") or own.get("--saves-new") or own.get("--saves-given") or [None])[-1]
    harm = "-" + own["--saves-harm"][-1] if "--saves-harm" in own else "-given" if "--saves-given" in own else ""
    return name and os.path.join(out or MENUS_OUT, SAVES, name + harm + program)


def given_saves(own, out=None):
    """The folder of the saves a script's --saves-given names, or None while nobody has laid any there."""
    folder = saves_folder({"--saves": own["--saves-given"]}, "", out)
    return folder if os.path.isdir(os.path.join(folder, SAVES_DRIVES[0])) and saves_in(folder) else None


def ready_saves(own, folder, program="", out=None):
    """Prepare FOLDER for the run, deleting it first for --saves-new, --saves-harm and --saves-given: empty for the
    first, a damaged copy for the second, a fresh copy for the third, else as it was left."""
    if "--saves-given" in own:
        source = given_saves(own, out)
        if source is None:
            raise SystemExit("menus/run.py: no saves in %s: copy the u and t folders of kept saves there (port/play's "
                             "--keep-saves makes them)" % saves_folder({"--saves": own["--saves-given"]}, "", out))
        shutil.rmtree(folder, ignore_errors=True)
        shutil.copytree(source, folder)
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
    """The settings that put the saves' drives in FOLDER, NAMED as the program names a host path."""
    return ["HALO2_PORT_DRIVE_%s=%s" % (letter.upper(), named(os.path.join(folder, letter))) for letter in SAVES_DRIVES]
