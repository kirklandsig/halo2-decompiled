#!/usr/bin/env python3
"""Test that the game refuses a network message that says more than there is room for.

    python3 port/compat/network_limits_test.py                       # all of them
    python3 port/compat/network_limits_test.py join_data             # these alone

A machine in a network game cannot trust what another one sends: a count, a size or an index in a message may lie
past the end of what it stands for. The console's program relies on it in a few places. The port checks there, under
GAME_BUILD, and refuses the message as the game refuses a damaged one. limits.py says how the tests run."""

import sys

import limits

if __name__ == "__main__":
    sys.exit(limits.main("port/compat/network_limits", "network limits", __doc__.split("\n")[0]))
