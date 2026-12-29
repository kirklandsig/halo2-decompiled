"""port/winplay/tests/test_rule_checkpoint.py: driver_rules/checkpoint.py: the stop while the game waits to make a checkpoint.

Begin with Corridor, the small world that the checks use, and with driven_checkpoint, which plays a whole stop with the
rule and without it."""

from winplay.driver_rules import checkpoint, with_rules
from winplay.driver_rules.checkpoint import Checkpoint
from winplay.tests.arms_worlds import Actor, Vitality
from winplay.tests.support import check


IDLE = 0
TIMED_REQUEST, OPEN_ENDED_REQUEST = checkpoint.WAITING
SAMPLE_TICKS = 4
WALK_PER_TICK = 0.066

# The game judges safety here. The driver allows extra time and distance in checkpoint.py.
GAME_SIGHT_TICKS = 90
DANGER_ALWAYS, DANGER_SEEN_RECENTLY, DANGER_VISIBLE = 4.0, 12.0, 15.0


class Corridor:
    """What the rule finds of the driver, in a small world: a corridor along x with a corner at 0, so that who stands past 0 is
    seen from (9, 0). The game asks for a checkpoint and checks for enemies every 12 ticks. It gives up if it cannot
    make the checkpoint on the first check at or after 240 ticks."""

    def __init__(self, x=1.0, foe=(9.0, 0.0, 0.0)):
        self.at, self.x, self.foe = [], x, foe
        self.tick, self.stage, self.since, self.safe, self.saw, self.made = 1000, TIMED_REQUEST, 1000, 0, 1000, None
        self.goals, self.said, self.sent = (9000, "there"), [], []
        self.s = {"later": 75, "goal": 0, "checkpoint": 0, "vitality": Vitality(30.0, 70.0, 1.0, 1.0),
                  "trail": [(-8.0 + 0.5 * n, 0.0, 0.0) for n in range(int(2 * (x + 8.0)) + 1)]}

    def later_level(self):
        return {"waits": {"there": (("stand", 1), ("aboard", 1))}}

    def later_sample(self, *more):
        pass

    def enemy(self, team):
        return team != 1

    def sees(self, a):
        return a.sight > 0

    def send(self, lines):
        self.sent += lines

    def log(self, line):
        self.said.append(line)

    def where(self, p):
        return "%.1f" % p[0]

    def shield(self, seconds, tick, pos, fw):
        return False

    def fight(self, seconds, tick, pos, fw):
        return abs(self.foe[0] - pos[0]) < 9.0

    def fight_end(self, tick, why):
        self.s["fight"]["on"] = False

    def retreat_step(self, tick, pos, fw):
        path = self.s["retreat_path"]
        while path and abs(path[0][0] - pos[0]) < 0.45:
            path.pop(0)
        if path:
            self.x -= SAMPLE_TICKS * WALK_PER_TICK
        return bool(path)

    def asked_at(self, tick, pos, holds=None):
        """Sample the open checkpoint request at TICK with the unit at POS.
        Return True if the checkpoint rule takes over movement to wait or retreat on this tick."""
        reads = {checkpoint.STAGE: self.stage, checkpoint.SINCE: self.since}
        if holds is not None:
            reads[checkpoint.HOLDS] = holds
        self.later_sample(0.0, tick, reads, None, pos, None)
        return self.shield(0.0, tick, pos, None)

    def play(self, ticks, walks=0.05):
        """The world for so many ticks: the unit's own rules, else it walks on; and the game's look every twelve."""
        for self.tick in range(self.tick, self.tick + ticks, SAMPLE_TICKS):
            pos = (self.x, 0.0, 0.0)
            if self.x > 0.0:
                self.saw = self.tick
            self.s["actors"] = [Actor(5, 58, 7, self.foe, 3 if self.x > 0.0 else 0, 1.0)]
            if not self.asked_at(self.tick, pos) and not self.fight(0.0, self.tick, pos, None):
                self.x += SAMPLE_TICKS * walks
            self.at.append(self.x)
            if self.stage == TIMED_REQUEST and self.tick % checkpoint.NEXT_LOOK == 0:
                self.look()

    def look(self):
        """Check whether the game can make a checkpoint here.
        Three consecutive safe checks make the checkpoint. An unsafe check resets the count."""
        away = abs(self.foe[0] - self.at[-1])
        seen = self.tick - self.saw < GAME_SIGHT_TICKS
        danger = (away < DANGER_ALWAYS or
                  (seen and away < DANGER_SEEN_RECENTLY) or
                  (self.x > 0.0 and away < DANGER_VISIBLE))
        self.safe = 0 if danger else self.safe + 1
        if self.safe == 3:
            self.stage, self.made = IDLE, self.tick
        elif self.tick - self.since >= checkpoint.REQUEST_LASTS:
            self.stage = IDLE


WithRule = with_rules(Corridor, None, (Checkpoint,))


def stands_until_made(unit):
    """Checks that the unit does not move from 1.0 in the nine samples until the game has made its checkpoint."""
    unit.play(60)
    assert unit.made and set(unit.at[:9]) == {1.0}, (unit.made, unit.at)


@check
def driven_checkpoint():
    """While the game waits to make a checkpoint the unit goes back round a corner and gets it; one without the rule, which
    stays to fight, does not. Near the middle of its volume, where the driver skips the shield, the rule holds too. With
    nobody in the way the unit stands still until the checkpoint is made."""
    without, unit = Corridor(), WithRule()
    without.play(400)
    unit.play(400)
    assert without.made is None and unit.made and min(unit.at) < -1.0 and unit.at[-1] > 0.0, (
        without.made, unit.made, min(unit.at), unit.at[-1])
    assert "keeping" not in unit.s and unit.s["return"] and unit.s["return"][-1][0] == 1.0, unit.s.get("return")
    assert len([x for x in unit.said if "waits to make" in x]) == 1 and any("has made its checkpoint" in x for x in unit.said), \
        unit.said
    near = WithRule()
    near.shield, near.s["fight"] = lambda *a: False, {"on": True}
    near.play(400)
    assert near.made and min(near.at) < -1.0 and near.s["fight"] == {"on": False}, (near.made, near.at)
    stands_until_made(WithRule(foe=(30.0, 0.0, 0.0)))
    return "behind the corner at %.1f, made after %d ticks" % (min(unit.at), unit.made - unit.since)


@check
def driven_checkpoint_added():
    """Check that applying the checkpoint rule twice returns the same driver class.
    A class without the required driver methods stays unchanged."""
    assert with_rules(WithRule, None, (Checkpoint,)) is WithRule, "added twice"
    assert with_rules(object, None, (Checkpoint,)) is object, "added to a driver that has nothing of it"


@check
def driven_checkpoint_not():
    """The unit does not stop on a ship, in a seat, with a low shield, on a level without the later rules, soon after a
    checkpoint or a failed stop, during a retreat, or in a lift as long as that carries it. It does not turn its back on
    an enemy at arm's length, but uses the time that is left once that one is beaten."""
    for state in ({"goal": 1, "later_step": {"there": (1, 0)}}, {"seat": {"seat": 0}}, {"vitality": Vitality(30.0, 70.0, 1.0, 0.2)},
                  {"later": None}, {"checkpoint": 950}, {"gave_up_at": 900}, {"retreat": 990}):
        unit = WithRule()
        unit.s.update(state)
        unit.play(20)
        assert "keeping" not in unit.s and not unit.said, state
    ride, still = WithRule(), 1008 + checkpoint.CARRIED_TICKS
    ride.s["actors"] = []
    for tick, height, stops in ((1000, 0.0, True), (1004, 1.0, False), (1008, 2.0, False), (1012, 2.0, False), (still, 2.0, True)):
        assert ride.asked_at(tick, (1.0, 0.0, height)) is stops, tick
    beside = WithRule(foe=(2.0, 0.0, 0.0))
    beside.play(20)
    assert not beside.said, "it turned its back on one at arm's length"
    beside.foe = (30.0, 0.0, 0.0)
    beside.play(60)
    assert beside.made and len(beside.said) == 2, (beside.made, beside.said)


@check
def driven_checkpoint_carried():
    """On a car that comes on faster than a unit walks the unit does not go back by the places it came by, which are in the air
    behind the car, neither during the ride nor soon after it, and they are forgotten."""
    foe = [Actor(5, 58, 7, (12.0, 0.0, 0.0), 3, 1.0)]
    for speed, rides in ((0.12, True), (WALK_PER_TICK, False)):
        unit = WithRule()
        unit.s["actors"] = foe
        for tick in range(1000, 1100, SAMPLE_TICKS):
            unit.later_sample(0.0, tick, {}, None, (speed * (tick - 1000), 0.0, 0.0), None)
            assert not unit.s.get("retreat_path"), tick
        at = (speed * 100, 0.0, 0.0)
        assert unit.asked_at(1100, at) is not rides and bool(unit.s.get("retreat_path")) is not rides, (speed, unit.s)
        assert bool(unit.s.get("trail")) is not rides, speed


@check
def driven_checkpoint_stepped_off():
    """Off a car or out of a tube that carried it, the unit does not go back to the last place it had there, which has no
    floor by then: the first stop after a ride finds no place of the ride in the trail."""
    ride_ends, stands_from = 1100, 1112
    unit, x = WithRule(), 0.0
    unit.since = ride_ends                      # (the game asks for the checkpoint as the ride ends)
    unit.s["actors"] = [Actor(5, 58, 7, (40.0, 0.0, 0.0), 3, 1.0)]
    for tick in range(1000, 1140, SAMPLE_TICKS):
        unit.stage = TIMED_REQUEST if tick >= unit.since else IDLE
        unit.asked_at(tick, (x, 0.0, 0.0))
        assert not unit.s.get("retreat_path"), (tick, unit.s["retreat_path"])
        unit.s.setdefault("trail", []).append((x, 0.0, 0.0))        # (as the driver notes it, after the rule's look)
        # (carried at 0.3 a tick as far as 30.0, where the enemy at 40.0 is in the way; three samples on foot; then it stands)
        x += SAMPLE_TICKS * (0.3 if tick < ride_ends else WALK_PER_TICK if tick < stands_from else 0.0)
    assert len([line for line in unit.said if "waits to make" in line]) == 1, unit.said


@check
def driven_checkpoint_lifted():
    """The places a unit came by are forgotten once it stands well above or below the newest of them, lifted or fallen; not up
    a stair, and not while it goes back by them."""
    trail = [(-1.0, 0.0, 0.0), (-0.5, 0.0, 0.0)]
    for at, back, kept in (((-0.4, 0.0, 4.4), False, False), ((-0.4, 0.0, -2.0), False, False), ((1.5, 0.0, 1.9), False, True),
                           ((-0.4, 0.0, 1.2), False, True), ((-0.4, 0.0, 4.4), True, True)):
        unit = WithRule()
        unit.s.update(trail=list(trail), retreat=900 if back else None)
        unit.later_sample(0.0, 1000, {}, None, at, None)
        assert bool(unit.s.get("trail")) is kept, (at, back)
    return "a lift of 4.4 and a fall of 2.0; a stair, a step and a way back are none"


@check
def driven_checkpoint_from_whom():
    """The unit also goes back from an enemy in the way that only the game has found, once the game has had time for another
    look. With no better place behind it the unit goes on at once, and does not stop again right away."""
    told = WithRule()
    told.s["actors"] = [Actor(5, 58, 7, (20.0, 0.0, 0.0), 0, 1.0)]
    looked = 1000 + checkpoint.NEXT_LOOK
    for tick, holds, back in ((1000, checkpoint.NOBODY, False), (1004, 77, False), (looked, 77, True)):
        assert told.asked_at(tick, (1.0, 0.0, 0.0), holds) and bool(told.s.get("retreat_path")) is back, tick
    held = WithRule()
    held.s["trail"] = [(1.0, 0.0, 0.0)]
    held.play(8)
    assert held.made is None and "keeping" not in held.s and len(held.said) == 2 and held.s["gave_up_at"] == 1000, held.said


@check
def driven_checkpoint_without_end():
    """For a request that has no end the unit stops no longer than for another, though its way back is barred; and from an enemy
    that comes after it, it goes back once for each request in each life."""
    here, foes = (1.0, 0.0, 0.0), lambda away: [Actor(5, 58, 7, (1.0 + away, 0.0, 0.0), 3, 1.0)]
    barred = WithRule()
    barred.stage, barred.s["actors"] = OPEN_ENDED_REQUEST, foes(8.0)
    stops = [barred.asked_at(tick, here) for tick in range(1000, 1000 + checkpoint.REQUEST_LASTS, SAMPLE_TICKS)]
    assert stops[0] and not stops[-1] and barred.s["gave_up_at"] > 1000, stops
    unit, later = WithRule(), 1044 + checkpoint.NEXT_STOP
    unit.stage = OPEN_ENDED_REQUEST
    for request, tick, away, back in ((1000, 1000, 8.0, True), (1000, 1040, 1.0, False), (1000, 1044, 3.0, False),
                                      (1000, later, 8.0, False), (later + 400, later + 400, 8.0, True), (1000, 1000, 8.0, True)):
        unit.since, unit.s["actors"] = request, foes(away)
        assert unit.asked_at(tick, here) is back and bool(unit.s.get("retreat_path")) is back, (request, tick)
    return "a stop of %d ticks" % (SAMPLE_TICKS * stops.index(False))


@check
def driven_checkpoint_old_way():
    """A stop does not walk along the path that an earlier retreat has left. A full shield or the unit's end can cut a
    retreat short, and from where the unit stands by then the rest of its path can lead over an edge."""
    calm = WithRule(foe=(30.0, 0.0, 0.0))
    calm.s.update(retreat_path=[(-7.0, 0.0, 0.0)], retreat_last=(-5.0, 0.0, 0.0))
    stands_until_made(calm)


@check
def driven_checkpoint_way_back():
    """The way back stops short of an enemy that the unit left behind, ends farther from the nearest enemy, and through a
    hall walked up and down is the hall's length, not the trail's."""
    unit = WithRule()
    unit.s["trail"] = [(-6.0, 0.0, 0.0), (-3.0, 0.0, 0.0), (0.0, 0.0, 0.0)]
    unit.s["actors"] = [Actor(5, 58, 7, (9.0, 0.0, 0.0), 3, 1.0), Actor(6, 58, 7, (-7.0, 0.0, 0.0), 0, 1.0)]
    unit.asked_at(1000, (3.0, 0.0, 0.0))
    assert unit.s["retreat_path"] == [(0.0, 0.0, 0.0)], unit.s
    toward = checkpoint.way_back([(-3.0, 0.0, 0.0), (0.0, 0.0, 0.0)], (1.0, 0.0, 0.0), [(-4.0, 0.0, 0.0)], 9.0)
    assert toward == [], toward
    hall = [(-0.5 * n, 0.0, 0.0) for n in range(17)]
    way = checkpoint.way_back(hall[::-1] + hall + hall[::-1], (0.0, 0.0, 0.0), [(5.0, 0.0, 0.0)], 9.0)
    assert way[-1] == (-8.0, 0.0, 0.0) and len(way) <= 9, way
