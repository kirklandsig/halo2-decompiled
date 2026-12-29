"""The small creatures of a swarm: which of them the driver sees, and how it fights them."""
import math
import struct

from driver import aim, objects, swarms, watches
from driver.enemies import Actor, SWARM
from tests.common import ORIGIN, check, fighter, pool_handle
from tests.worlds import read_memory_range

ENEMY = Actor(3, 60, 3, (5.0, 0.0, 0.0), 2, 2.0)
RECORD = 0x150                                          # where these creatures' record of the swarm begins
CREATURE_SALT, ACTOR_SALT = 0xe100, 0xe4a2


class Creatures:
    """The game's pool with these creatures in it, each a dict. A key that is left out is as in a live creature of a swarm.
    "place" is where it is, "leader" who leads it (0 a swarm, 1 a flock), and "going" the ticks until destruction,
    0 for no countdown. "on" is the handle of what it sits on, "left" what is left of it, and "actor" the number of its swarm's
    actor. "active" is 0 for one that is not in play."""
    POOL = 0x300000

    def __init__(self, *creatures):
        header = objects.POOL_HEADER
        self.parts = {self.POOL: bytearray(header.size * watches.POOL_SIZE)}
        for i, one in enumerate(creatures):
            raw, at = bytearray(swarms.SIZE), 0x400000 + 0x1000 * i
            header.pack_into(self.parts[self.POOL], header.size * i, CREATURE_SALT, one.get("active", 1),
                             swarms.CREATURE, 0, at)
            struct.pack_into("<3f", raw, objects.PLACE, *one.get("place", (4.0, 0.0, 0.0)))
            struct.pack_into("<I", raw, objects.PARENT, one.get("on", 0xffffffff))
            struct.pack_into("<f", raw, swarms.LEFT, one.get("left", 1.0))
            struct.pack_into("<h", raw, swarms.TEAM, 4)
            struct.pack_into("<i", raw, swarms.LEADER, one.get("leader", 0))
            struct.pack_into("<h", raw, swarms.RECORD, RECORD)
            struct.pack_into("<h", raw, swarms.GOING, one.get("going", 0))
            struct.pack_into("<I", raw, RECORD + swarms.RECORD_ACTOR, pool_handle(ACTOR_SALT, one.get("actor", 7)))
            self.parts[at] = raw

    def memory(self, address, size):
        return read_memory_range(self.parts.items(), address, size)


@check
def swarm_is_read():
    """Each creature of a swarm, with the sight of its swarm's one actor; none that is dead, bursts, sits on a body, is
    not in play or belongs to a flock."""
    first, second = pool_handle(CREATURE_SALT, 0), pool_handle(CREATURE_SALT, 1)
    # Only the low half of the parent handle determines whether a creature sits on a body.
    there = Creatures({}, {"place": (1.0, 2.0, 0.5), "actor": 9, "on": 0x1234ffff},
                      {"left": 0.0}, {"going": 5}, {"on": second},
                      {"active": 0}, {"leader": 1}, {"place": (math.nan, 0.0, 0.0)})
    d, _, _ = fighter([])
    d.memory = there.memory
    assert d.swarmers({watches.POOL: there.POOL}, {7: 3}) == [
        Actor(first, SWARM, 4, (4.0, 0.0, 0.0), 3, 1.0), Actor(second, SWARM, 4, (1.0, 2.0, 0.5), None, 1.0)]
    assert not d.swarmers({}, {})
    d.actors(100, {watches.POOL: there.POOL, watches.TEAM: 1}, ORIGIN, (1.0, 0.0, 0.0))
    assert [a.squad for a in d.s["actors"]] == [SWARM, SWARM], d.s["actors"]


def swarm(*places):
    """A swarm's creatures in these places, as the driver reads them."""
    return [Actor(pool_handle(CREATURE_SALT, i), SWARM, 4, place, 3, 1.0) for i, place in enumerate(places)]


@check
def swarm_is_fired_at():
    """Check that the driver shoots swarm creatures even at arm's length, where it strikes other enemies.
    It never throws a grenade at a swarm, however many creatures are together. With no ammunition
    hands issues a blow for a creature within reach, but the fight excludes it from the targets.
    The driver does not approach one for a blow."""
    for foes, rounds, does, never in ((swarm((1.0, 0.0, 0.0)), 60, "down right-trigger", "b-button"),
                                      ([ENEMY._replace(place=(1.0, 0.0, 0.0))], 60, "b-button", "trigger"),
                                      (swarm((1.0, 0.0, 0.0)), 0, "b-button", "trigger"),
                                      (swarm((5.0, 0.0, 0.0), (5.5, 0.0, 0.0)), 60, "down right-trigger", "left-")):
        d, _, _ = fighter(foes)
        d.s.update(rounds=(rounds, 0), grenades=(2, 0))
        f, away = {"at_it": 0, "blows": 0, "bursts": 0}, foes[0].place[0]
        lines = [line for _, line in d.hands(f, 1000, ORIGIN, away, foes[0], True, True, 0)]
        assert any(does in line for line in lines) and not any(never in line for line in lines), (foes, rounds, lines)
    d, _, _ = fighter(swarm((2.0, 0.0, 0.0)))
    d.s["rounds"] = 0, 0
    assert not d.for_a_blow({}, 2.0, d.s["actors"][0], ORIGIN, 1)


@check
def swarm_out_of_reach():
    """Creatures on the floor under a walkway do not hold the unit in a fight, nor do any once it has nothing left to
    fire: a blow goes over them. Another enemy holds it in both places."""
    under, beside = (0.3, 0.2, -2.5), (2.0, 0.0, 0.0)
    for foes, rounds, fights in ((swarm(under), (60, 0), False), (swarm(beside), (0, 0), False),
                                 (swarm(beside), (60, 0), True), ([ENEMY._replace(place=under)], (60, 0), True),
                                 ([ENEMY._replace(place=beside)], (0, 0), True)):
        d, _, _ = fighter(foes)
        d.s.update(rounds=rounds, actors_read=1000)
        assert bool(d.fight(1.0, 1000, ORIGIN, (1.0, 0.0, 0.0))) == fights, (foes, rounds)


@check
def grenade_beside_a_swarm():
    """Creatures by an enemy do not make it two worth a grenade."""
    d, _, _ = fighter([ENEMY._replace(left=0.5)] + swarm((5.5, 0.0, 0.0), (5.0, 0.5, 0.0)))
    assert not d.throw({}, 1000, ORIGIN, 5.0, d.s["actors"][0])
    d.s["actors"].append(Actor(4, 60, 3, (5.5, 0.0, 0.0), 2, 0.5))
    assert d.throw({}, 1000, ORIGIN, 5.0, d.s["actors"][0])


@check
def swarm_is_not_hunted():
    """It comes by itself: nobody goes to look for it, as for another enemy. A stand with no other enemy left tells of it."""
    d, _, log = fighter(swarm((6.0, 0.0, 0.0)) + [ENEMY])
    assert d.to_hunt(ORIGIN, 20.0) == [ENEMY]
    d.s["actors"] = swarm((6.0, 0.0, 0.0))
    for tick in range(0, 1000, 50):
        assert not d.hunt_when_healed(0.0, tick, ORIGIN, (1.0, 0.0, 0.0), 20.0)
    assert any("nobody to go to" in line and "squad swarm" in line for line in log), log


@check
def nobody_to_go_to_but_a_swarm():
    """The log names a creature, or an enemy whose squad was not read, like any other, and those left alone are enemies
    again."""
    d, _, log = fighter(swarm((6.0, 0.0, 0.0)) + [ENEMY._replace(squad=None)])
    d.s["left_alone"] = {3: ENEMY.place}
    for tick in range(1000, 1301, 30):
        d.forget_spent(tick)
    assert "left_alone" not in d.s and any("squad swarm at" in line and "squad None at" in line for line in log), log


@check
def aim_at_a_creature():
    """The view goes lower for a small creature than for a unit that stands in the same place, and to that unit's feet with
    a weapon whose rounds burst."""
    d, _, _ = fighter([])
    d.now = 1.0
    d.push_before = lambda *more: (0.0, (0.0, 0.0), (0.0, 0.0), (1.0, 1.0))
    d.look = type("Look", (), {"push": staticmethod(lambda x, y, *more: ((x, y), 0.1)),
                               "stick": staticmethod(lambda x, y: (x, y))})
    up = [d.aim({}, a, ORIGIN, 0.0, 0.0)[3][1] for a in (ENEMY, swarm(ENEMY.place)[0])]
    d.s.update(weapon=5, bursting=5, rounds=(6, 0))
    up.append(d.aim({}, ENEMY, ORIGIN, 0.0, 0.0)[3][1])
    want = [-math.degrees(math.atan2(low, 5.0)) for low in (aim.MIDDLE, aim.SMALL_MIDDLE, aim.FEET)]
    assert all(abs(a - b) < 0.01 for a, b in zip(up, want)), (up, want)
