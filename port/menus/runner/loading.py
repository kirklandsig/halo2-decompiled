"""port/play's run harness as a module: read and called, never changed."""
import importlib.util
import sys

from runner import PLAY_RUN


def load_play_run():
    """port/play/run.py: its reader of scripts, its caches and its locks. No compiled copy is left beside it."""
    spec = importlib.util.spec_from_file_location("port_play_run", PLAY_RUN)
    module = importlib.util.module_from_spec(spec)
    before, sys.dont_write_bytecode = sys.dont_write_bytecode, True
    try:
        spec.loader.exec_module(module)
    finally:
        sys.dont_write_bytecode = before
    return module
