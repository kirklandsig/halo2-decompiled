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
    It records the last pitch change requested. The caller limits how much of it is made in one sample."""
    class Even(look.Look):
        up = 0.0

        def push(self, side, up, *more):
            self.up = up
            return super().push(side, up, *more)
    return Even([0.0, 1.0], 2.0, ((0.0, 1.0), (0.0, 1.0)), (100.0, 100.0))


def driver_with(rules, goal, foe, small=False, **state):
    """The driver with these rules at a volume of the sixth level, and an enemy at a place that sees the unit.
    SMALL: that is a creature of a swarm. STATE: what else the driver knows."""
    if not os.path.isfile(DRIVER):
        raise Skip("port/play/drive.py is not there")
    loaded = load_script("winplay_own_driver", DRIVER)
    parts = sys.modules["driver"]           # (its package, as this copy has just loaded it)
    d = with_rules(loaded.Driver, parts, rules)(lambda lines: 0, lambda: "", lambda text: None)
    d.look = even_look(parts.look)
    enemy = parts.enemies.Actor(7, parts.enemies.SWARM if small else 125, 6, foe, 3, 2.0)
    d.s.update(level=6, goal=parts.levels.level6.GOALS.index(goal), origin=(0.0, 0.0, 0.0), start_facing=0.0, team=1,
               rounds=(60, 60), actors=[enemy])
    d.s.update(state)
    return d
