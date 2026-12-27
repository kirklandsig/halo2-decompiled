"""port/winplay/driver_rules/no_swarm_fight.py: a swarm that no shot can reach is no reason to stop.

The small creatures of a swarm run straight at the unit, and where it stands on a walkway they gather on the floor under it.
The driver takes them for close, begins a fight with them as soon as the last one is over, and never gets on its way again.
With nothing left to fire it is the same on one floor, since a blow goes over them. So such creatures are left out of its
fights, and the unit walks on."""

from winplay.driver_rules import Rule

REACH_HIGH = 1.5                # a creature farther above or below the unit than this is on another floor


class NoSwarmFight(Rule):
    """The driver's choice of whom to fight."""

    USES = ("dry", "fight_with")
    NEEDS = ("enemies.SWARM",)

    def fight_with(self, tick, pos, f):
        """The driver's own choice without them: they count as passed over, like those behind a wall."""
        foes, seeing, hidden = super().fight_with(tick, pos, f)
        dry = self.dry()
        left_out = [x for x in foes if x.actor.squad == self.parts.enemies.SWARM and
                    (dry or abs(x.actor.place[2] - pos[2]) > REACH_HIGH)]
        return [x for x in foes if x not in left_out], [x for x in seeing if x not in left_out], hidden + len(left_out)
