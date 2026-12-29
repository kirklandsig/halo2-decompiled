"""Locate build files and scripts, load scripts from other folders and shorten paths for reports."""

import importlib.util
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.append(os.path.join(ROOT, "tools"))
import source_tree  # noqa: E402  (where a file of the game lies)

BUILD = os.path.join(ROOT, "build")
OUT = os.path.join(BUILD, "winplay")
PORT_OUT = os.path.join(BUILD, "port")
LINK = os.path.join(ROOT, "port", "link.py")
PLAY = os.path.join(ROOT, "port", "play")
PLAY_RUN = os.path.join(PLAY, "run.py")
PLAY_LETTERS = os.path.join(BUILD, "play", "map-letters.tsv")
SCRIPTS = os.path.join(HERE, "scripts")     # the harness's own gamepad scripts (--then)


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
    """Hide the player's executable and strip the checkout root from host and Wine paths that use forward slashes."""
    for path in HIDDEN:
        text = text.replace(path, "(the player's executable)")
    for lead in ("Z:" + ROOT + "/", "Z:" + ROOT, "z:" + ROOT + "/", ROOT + "/", ROOT):
        text = text.replace(lead, "")
    return text


def wine_path(path):
    """A host path as the Windows program sees it: Wine's Z: drive is the host's root folder."""
    return "Z:" + os.path.abspath(path)
