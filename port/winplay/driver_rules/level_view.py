"""Skip a passing shot if aiming at the chosen enemy would interfere with leveling the view.

The driver levels a steeply tilted view before taking a step, as after a rest. It also turns to fire as it walks.
If the unit lands among enemies after leaving a vehicle, aiming at one just below its feet can undo the correction
on every sample. The unit can stand there until it dies.

While the driver levels the view, keep its chosen target only if the aim is within LEVEL_WITHIN degrees of horizontal.
Otherwise skip the shot without choosing another target."""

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
    NEEDS = ("aim.MIDDLE", "aim.SMALL_MIDDLE", "enemies.SWARM", "view.LEVEL_WITHIN")

    def passing_target(self, tick, pos, g):
        """Return the driver's chosen target unless the view is tilting and the aim is too steep.
        In that case, return None if the aim is more than LEVEL_WITHIN degrees above or below horizontal.
        The driver aims lower at the small creatures of a swarm than at others."""
        a, aim = super().passing_target(tick, pos, g), self.parts.aim
        if a is None or not self.s.get("tilt"):
            return a
        below_eye = aim.SMALL_MIDDLE if a.squad == self.parts.enemies.SWARM else aim.MIDDLE
        return a if abs(degrees_up(a.place, pos, below_eye)) <= self.parts.view.LEVEL_WITHIN else None
