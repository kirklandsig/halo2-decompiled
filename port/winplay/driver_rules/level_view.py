"""port/winplay/driver_rules/level_view.py: the view is level again before the unit fires at somebody above or below it.

The driver takes no step while its view is far up or down, as after a rest: it levels the view first. And it fires while it
walks, for which it turns the view to the nearest enemy. With that one under the unit's feet, or a step below it, each undid
the other in every sample, and the unit stood there until it was dead. That is where a unit comes down that leaves a vehicle
over a group of enemies. So while the view is being levelled the only target is one that is itself level with the unit."""

import math

from winplay.driver_rules import Rule
from winplay.geometry import flat

LEAST_FAR = 0.3                 # the driver's aim takes nobody for nearer than this, seen from above


def degrees_up(place, pos, below_eye):
    """How far up, or down below 0, the driver's aim turns the view for an enemy at a place."""
    return math.degrees(math.atan2(place[2] - pos[2] - below_eye, max(flat(place, pos), LEAST_FAR)))


class LevelView(Rule):
    """The driver's choice of whom to fire at as it walks."""

    USES = ("passing_target", "risen", "tilt")
    NEEDS = ("aim.MIDDLE", "view.LEVEL_WITHIN")

    def passing_target(self, tick, pos, g):
        """The driver's own choice, but None for an enemy above or below the unit while the view is being levelled."""
        a, parts = super().passing_target(tick, pos, g), self.parts
        off = a is not None and abs(degrees_up(a.place, pos, parts.aim.MIDDLE)) > parts.view.LEVEL_WITHIN
        return None if off and self.s.get("tilt") else a
