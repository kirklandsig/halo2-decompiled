#!/usr/bin/env python3
"""port/compat/console_data_test.py: builds and runs console_data_test.cpp, places where the game's source named another piece
of the console's data than the console's code does, or left one out. Each is built from the game's own file at both build
levels, as in game_build_blocks_test.py, whose runner this uses.

    python3 port/compat/console_data_test.py

Needs clang with a 32-bit host C library. Prints a line for each check; the exit status is 0 when every one passes."""

import sys

sys.dont_write_bytecode = True
import game_build_blocks_test

# part 1, "where a sound's data goes on", is not run yet: the mend it checks waits for the answer of the file's author
TESTS = ((2, "the physics library's services"),)

if __name__ == "__main__":
    sys.exit(game_build_blocks_test.main(TESTS, "port/compat/console_data_test.cpp", "PORT_DATA_TEST",
                                         "the console's data"))
