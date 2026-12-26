"""The folders of the tools, and those a run of the game gets."""
import os
import shutil

SPEED = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))         # port/speed
ROOT = os.path.dirname(os.path.dirname(SPEED))
HOST = os.path.join(SPEED, "host")                      # the C files
OUT = os.path.join(ROOT, "build", "speed")              # a folder a run, by its name
PLAY = os.path.join(ROOT, "port", "play", "run.py")     # the play harness
PROGRAM = "image-run.elf"                               # the copy of its program that a run keeps
DRIVES = ("root", "run")        # what the game writes: its drives, and the folder it is started in


def fresh(folder, *inside):
    """Delete FOLDER and its contents, recreate it with the subdirectories named in INSIDE, and return its path."""
    shutil.rmtree(folder, ignore_errors=True)
    for name in inside or ("",):
        os.makedirs(os.path.join(folder, name))
    return folder


def drop_drives(folder):
    """Remove the run's drive and working directories, which can contain copies of the user's data."""
    for name in DRIVES:
        shutil.rmtree(os.path.join(folder, name), ignore_errors=True)


def drop_pictures(folder):
    """Delete .bmp and .png files directly in FOLDER because screenshots can contain the user's data."""
    for name in os.listdir(folder):
        if name.endswith((".bmp", ".png")):
            os.unlink(os.path.join(folder, name))


def kept_program(folder):
    """The program a run kept, or None."""
    path = os.path.join(folder, PROGRAM)
    return path if os.path.exists(path) else None


def write(path, text):
    with open(path, "w") as f:
        f.write(text)


def shown(path):
    """A path as the tools print it, from the repository's root."""
    return os.path.relpath(path, ROOT)
