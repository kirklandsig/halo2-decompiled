#!/usr/bin/env python3
"""Test that a level which asks for more than the game has room for does not end it.

    python3 port/compat/level_limits_test.py                         # all of them
    python3 port/compat/level_limits_test.py repeated_effect         # these alone

A level that somebody made or changed can have more parts of a kind than the console's program has places for, or data
on which one of its loops never ends. Under GAME_BUILD the game skips the surplus, leaves the loop or refuses the level.
Some checks report the problem once in the log (include/base/game_notes.h). limits.py says how the tests run."""

import sys

import limits

if __name__ == "__main__":
    sys.exit(limits.main("port/compat/level_limits", "level limits", __doc__.split("\n")[0]))
