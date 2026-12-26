#!/usr/bin/env python3
"""Test that a file which says more than there is room for, or cannot be read, does not end the game.

    python3 port/compat/file_limits_test.py                          # all of them
    python3 port/compat/file_limits_test.py lost_checkpoint          # these alone

A saved game, a profile or a settings file can come from somebody else, and a disk can fail. Under GAME_BUILD the game looks
at a text's end, a count or a place in a list before it uses one that a file gives. limits.py says how the tests run."""

import sys

import limits

if __name__ == "__main__":
    sys.exit(limits.main("port/compat/file_limits", "file limits", __doc__.split("\n")[0]))
