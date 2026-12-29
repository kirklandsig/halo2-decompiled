#!/usr/bin/env python3
"""port/online/full_house_plans_test.py: build and run full_house_plans_test.cpp.
It checks the full house test's own planning in a made-up world: whom the host
puts where, what its drivers do, which copies hear of a meeting, whom a copy may
still hear, and whether a crate has ground under it.

    python3 port/online/full_house_plans_test.py                # needs no game data, some seconds
    python3 port/online/full_house_plans_test.py --online DIR   # the full house test's files from DIR

Needs Linux and the port's compiler. Output: build/port/full-house-plans/. Exit status 0 when every check passes."""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import build_test  # noqa: E402

NAME = "full_house_plans_test"


def main():
    online, out = build_test.parts_test_options(__doc__.split("\n\n")[0], "full-house-plans")
    return build_test.run_parts_test(NAME, online, out)


if __name__ == "__main__":
    sys.exit(main())
