"""port/winplay/tests/test_rule_no_swarm_fight.py: driver_rules/no_swarm_fight.py, with the driver's own fights."""

from winplay.driver_rules.no_swarm_fight import NoSwarmFight
from winplay.tests.own_driver import driver_with
from winplay.tests.support import check

PLAIN = 3062                    # a volume on whose way the driver fights whoever comes near
SAMPLES, TICKS = 300, 4         # 40 seconds of play, by the game's ticks from one sample to the next
FACING = (1.0, 0.0, 0.0)


def samples_held(rules, foe, rounds, small=True):
    """In how many of the SAMPLES the driver's fight holds a unit that stands 2.5 over the ground beside an enemy at FOE."""
    d = driver_with(rules, PLAIN, foe, small, rounds=rounds)
    held = 0
    for k in range(SAMPLES):
        tick = 1000 + TICKS * k
        d.now = tick / 30.0
        d.s.update(view=(0.0, 0.0), facing=FACING, newest_tick=tick)
        held += bool(d.fight(d.now, tick, (0.0, 0.0, 2.5), FACING))
    return held


@check
def no_swarm_fight_walks_on():
    """Creatures on the floor under the unit, or beside one with nothing to fire, do not hold it. The driver alone they hold;
    should it get by one day, the check says that the rule can go."""
    said = []
    for what, *world in (("under it", (0.3, 0.2, 0.0), (60, 60)), ("beside it, with nothing to fire", (2.0, 0.0, 2.5), (0, 0))):
        own, ruled = samples_held((), *world), samples_held((NoSwarmFight,), *world)
        assert ruled == 0, "%s: held in %d samples" % (what, ruled)
        said.append("%s: %s" % (what, "held in %d of %d samples without the rule" % (own, SAMPLES) if own else
                                "not held without the rule, which can go"))
    return "; ".join(said)


@check
def no_swarm_fight_leaves_the_rest():
    """A creature that a shot can reach is fought as before, and so is any other enemy, on a lower floor or with nothing to fire."""
    for what, *world in (("a creature beside it", (2.0, 0.0, 2.5), (60, 60)),
                         ("another enemy below", (0.3, 0.2, 0.0), (60, 60), False),
                         ("another enemy, nothing to fire", (2.0, 0.0, 2.5), (0, 0), False)):
        own, ruled = samples_held((), *world), samples_held((NoSwarmFight,), *world)
        assert own == ruled > 0, "%s: %d samples, and %d with the rule" % (what, own, ruled)
