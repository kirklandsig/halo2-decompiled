"""port/winplay/paths.py: where everything lies, scripts of other folders loaded as modules, and paths as a report may show them."""

import importlib.util
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
BUILD = os.path.join(ROOT, "build")
OUT = os.path.join(BUILD, "winplay")
PORT_OUT = os.path.join(BUILD, "port")
LINK = os.path.join(ROOT, "port", "link.py")
PLAY = os.path.join(ROOT, "port", "play")
PLAY_RUN = os.path.join(PLAY, "run.py")
PLAY_LETTERS = os.path.join(BUILD, "play", "map-letters.tsv")
SCRIPTS = os.path.join(HERE, "scripts")     # the harness's own gamepad scripts (--then)
RESUME_SCRIPT = os.path.join(HERE, "starts", "resume.txt")     # the menus to a kept save (--saves-from)


def refuse(text):
    """The command ends with the reason why it cannot do what it was asked."""
    raise SystemExit("run.py: " + text)


def load_script(name, path):
    """A script of another folder as a module, with no __pycache__ left beside it."""
    spec = importlib.util.spec_from_file_location(name, path)
    module = importlib.util.module_from_spec(spec)
    before, sys.dont_write_bytecode = sys.dont_write_bytecode, True
    try:
        spec.loader.exec_module(module)
    finally:
        sys.dont_write_bytecode = before
    return module


def load_play(path=PLAY_RUN):
    """port/play/run.py: its script reader, frame keeper, frame counts and map letters are used as they are."""
    if not os.path.isfile(path):
        refuse("port/play/run.py is not there; port/winplay reads its scripts and frames with it")
    return load_script("port_play_run", path)


HIDDEN = []     # paths a report never shows: the player's executable, as the host and as Wine spell it


def tidy(text):
    """A line of the run's own with this checkout's folder taken out of its paths (as Linux and as Wine's Z: drive spell it),
    and the player's executable never named."""
    for path in HIDDEN:
        text = text.replace(path, "(the player's executable)")
    for lead in ("Z:" + ROOT + "/", "Z:" + ROOT, "z:" + ROOT + "/", ROOT + "/", ROOT):
        text = text.replace(lead, "")
    return text


def wine_path(path):
    """A host path as the Windows program sees it: Wine's Z: drive is the host's root folder."""
    return "Z:" + os.path.abspath(path)
