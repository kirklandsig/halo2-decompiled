"""port/winplay/tests/own_driver.py: port/play's own driver with rules of driver_rules/ before it, for the checks that need its
real view, aim and fights. What it reads of the game a check gives it."""

import os
import sys

from winplay.driven import DRIVER
from winplay.driver_rules import with_rules
from winplay.paths import load_script
from winplay.tests.support import Skip


def even_look(look):
    """Return the driver's look control without a curve or a ramp.
    It records the last pitch change requested."""
    class Even(look.Look):
        up = 0.0

        def push(self, side, up, *more):
            self.up = up
            return super().push(side, up, *more)
    return Even([0.0, 1.0], 2.0, ((0.0, 1.0), (0.0, 1.0)), (100.0, 100.0))


def driver_with(rules, goal, foe, **state):
    """Return the driver with RULES before its own and the index of GOAL in the sixth level's goals.
    One enemy stands at FOE and sees the unit. STATE overrides the initial state. Setting later selects another
    level's list of goals."""
    if not os.path.isfile(DRIVER):
        raise Skip("port/play/drive.py is not there")
    loaded = load_script("winplay_own_driver", DRIVER)
    parts = sys.modules["driver"]           # (its package, as this copy has just loaded it)
    d = with_rules(loaded.Driver, parts, rules)(lambda lines: 0, lambda: "", lambda text: None)
    d.look = even_look(parts.look)
    enemy = parts.enemies.Actor(7, 125, 6, foe, 3, 2.0)
    d.s.update(level=6, goal=parts.levels.level6.GOALS.index(goal), origin=(0.0, 0.0, 0.0), start_facing=0.0, team=1,
               rounds=(60, 60), actors=[enemy])
    d.s.update(state)
    return d
