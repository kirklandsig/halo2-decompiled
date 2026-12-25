"""The other folders' programs as modules: read and called, never changed."""
import importlib
import importlib.util
import os
import sys

from runner import LINKER, PLAY_RUN


def load_module(name, path):
    """The Python file at PATH as a module called NAME, with no compiled copy left beside it."""
    spec = importlib.util.spec_from_file_location(name, path)
    module = importlib.util.module_from_spec(spec)
    before, sys.dont_write_bytecode = sys.dont_write_bytecode, True
    try:
        spec.loader.exec_module(module)
    finally:
        sys.dont_write_bytecode = before
    return module


def load_play_run():
    """port/play/run.py: its reader of scripts, its caches and its locks."""
    return load_module("port_play_run", PLAY_RUN)


def load_linker(part):
    """The module PART of port/linker/, which knows both programs' records."""
    folder = os.path.dirname(LINKER)
    if folder not in sys.path:
        sys.path.append(folder)
    before, sys.dont_write_bytecode = sys.dont_write_bytecode, True
    try:
        return importlib.import_module("%s.%s" % (os.path.basename(LINKER), part))
    finally:
        sys.dont_write_bytecode = before
