"""port/winplay/tests/test_rule_level_view.py: driver_rules/level_view.py, with the driver's own view and fire on the move."""

import math
import os
import sys

from winplay.driven import DRIVER
from winplay.driver_rules import with_rules
from winplay.driver_rules.level_view import LevelView
from winplay.paths import load_script
from winplay.tests.support import Skip, check

TICKS = 4                       # the game's ticks from one sample to the next,
STEP, TURN = 0.13, 12.0         # and how far the unit walks in them, and by how many degrees its view turns at the most
HEAD = 0.55                     # how high a unit stands on another one's head,
ON_IT = 0.6                     # and how far from its middle it still does
SAMPLES = 200                   # some 27 seconds of play, more than a unit lives under fire


def even_look(look):
    """Return the driver's look control without a curve or a ramp.
    It records the last pitch change requested. The caller limits that change to TURN degrees per sample."""
    class Even(look.Look):
        up = 0.0

        def push(self, side, up, *more):
            self.up = up
            return super().push(side, up, *more)
    return Even([0.0, 1.0], 2.0, ((0.0, 1.0), (0.0, 1.0)), (100.0, 100.0))


def driver_with(rules, foe, rested):
    """port/play's driver with these rules, on a goal where it fights nobody, and an enemy at a place that sees the unit.
    RESTED: it comes from a rest, for which its view was on the floor."""
    if not os.path.isfile(DRIVER):
        raise Skip("port/play/drive.py is not there")
    loaded = load_script("winplay_level_view_driver", DRIVER)
    parts = sys.modules["driver"]           # (its package, as this copy has just loaded it)
    d = with_rules(loaded.Driver, parts, rules)(lambda lines: 0, lambda: "", lambda text: None)
    d.look = even_look(parts.look)
    d.s.update(level=6, goal=parts.levels.level6.GOALS.index(3121), origin=(0.0, 0.0, 0.0), fa=0.0, team=1, rounds=(60, 60),
               actors=[parts.enemies.Actor(7, 125, 6, foe, 3, 2.0)])
    if rested:
        d.s["rested"] = True
    return d


def samples_to_get_by(rules, foe, height, pitch, rested):
    """Return the zero-based indexes of the sample when the unit walks 2.0 units and the first sample when it aims.
    Each result is None if that event never occurs within SAMPLES.
    HEIGHT is the unit's height above the enemy's floor when it is off the enemy's head.
    PITCH is the initial viewing angle in degrees."""
    d = driver_with(rules, foe, rested)
    x, aimed = 0.0, None
    for k in range(SAMPLES):
        tick, up = 1000 + TICKS * k, math.radians(pitch)
        pos, facing = (x, 0.0, HEAD if abs(x - foe[0]) < ON_IT else height), (math.cos(up), 0.0, math.sin(up))
        d.now, d.look.up = tick / 30.0, 0.0
        d.s.update(view=(0.0, pitch), fw_seen=facing, newest_tick=tick)
        if not d.quiet(pos, facing, tick):  # (the walk waits as long as the view is on its way to level)
            x += STEP
        if d.moving(tick, pos) and aimed is None:
            aimed = k
        pitch += max(-TURN, min(TURN, d.look.up))
        if x >= 2.0:
            return k, aimed
    return None, aimed


@check
def level_view_walks_on():
    """With an enemy under its feet, or a step below it after a rest, the unit walks on. The driver alone stands there; should
    it get by one day, the check says that the rule can go."""
    said = []
    for what, *world in (("on an enemy", (0.1, 0.0, 0.0), 0.0, 0.0, False),
                         ("above one, after a rest", (2.5, 0.0, 0.0), 1.2, -60.0, True)):
        own, ruled = samples_to_get_by((), *world)[0], samples_to_get_by((LevelView,), *world)[0]
        assert ruled is not None and ruled < SAMPLES // 2, "%s: %s samples" % (what, ruled)
        said.append("%s %d samples, %s" % (what, ruled, "never without the rule" if own is None else
                                           "and %d without the rule, which can go" % own))
    return "; ".join(said)


@check
def level_view_leaves_the_rest():
    """An enemy that is level with the unit is aimed at from the first sample on, though the view comes up from the floor."""
    world = ((4.0, 0.0, 0.0), 0.0, -60.0, True)
    own, ruled = samples_to_get_by((), *world), samples_to_get_by((LevelView,), *world)
    assert own == ruled and ruled[1] == 0, (own, ruled)
