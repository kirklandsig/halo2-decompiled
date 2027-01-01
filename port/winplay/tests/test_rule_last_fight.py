"""port/winplay/tests/test_rule_last_fight.py: driver_rules/last_fight.py: the last level's hall and the fight on its round
floor. Start with unit_at to set up the stand-in driver and look_on_floor to give the rule one look at an opponent."""

import math
from types import SimpleNamespace

from winplay.driver_rules import last_fight, with_rules
from winplay.driver_rules.last_fight import LastFight
from winplay.geometry import angle_change, bearing
from winplay.tests.arms_worlds import Actor
from winplay.tests.support import check

FIGHT_SAMPLE_TICKS = 12
PURSUIT_PER_TICK = 0.05        # maximum distance the opponent covers in one tick
PUSH_STOP_DISTANCE = 0.05     # a push brings the unit no nearer to its target than this
LATER_GO_TICKS = 4            # the ticks of one step along a planned way


class StandInDriver:
    """What the rule finds of the driver, and what it calls: a unit on a floor, moved by its pushes."""
    goals, o = (last_fight.GUARDS, last_fight.HALL, last_fight.DOOR), {"fight_range": 9.0, "fight_near": 4.0}

    def __init__(self, start):
        self.s, self.at, self.dropped, self.lines = {"later": last_fight.LEVEL, "goal": 1}, list(start), False, []

    def step(self, to, far, near):
        """Move at most far toward to, stopping near units short of it. Only the horizontal position changes."""
        d = math.hypot(to[0] - self.at[0], to[1] - self.at[1])
        k = min(1.0, max(0.0, d - near) / d, far / d) if d > 1e-6 else 0.0
        for i in (0, 1):
            self.at[i] += k * (to[i] - self.at[i])

    def push(self, pos, fw, to, ticks, tick, why, **more):
        if self.dropped:                        # Walk for at most one sample. Jumps use all their ticks.
            duration = ticks if more.get("jump") else min(ticks, FIGHT_SAMPLE_TICKS)
            self.step(to, last_fight.RING_PER_TICK * duration, PUSH_STOP_DISTANCE)

    def send(self, lines):
        self.dropped = "+0 drop" in lines

    def reset_walk(self):
        self.s.pop("no_way_said", None)

    def later_walk(self, seconds, tick, reads, pos, fw, goal):
        self.lines.append("walk %s" % (goal,))

    def later_go(self, seconds, tick, reads, pos, fw, key, to):
        self.step(to["point"], last_fight.RING_PER_TICK * LATER_GO_TICKS, to["near"])

    def fight(self, seconds, tick, pos, fw, stand=False):
        return math.dist(self.s["actors"][0].place, pos) <= self.o["fight_near"]

    def shield(self, seconds, tick, pos, fw):
        return True

    def restored(self, seconds, tick, pos):
        return bool(self.s.get("restored"))

    def hidden(self, a, far, tick):
        return True

    def look_at(self, place, pos, fw, tick, most=12.0):
        return False

    def log(self, text):
        self.lines.append(text)

    def later_stop(self):
        pass

    def fight_end(self, tick, why):
        pass

    def where(self, p):
        return "(%.1f %.1f %.1f)" % tuple(p)


def unit_at(start):
    """Returns a unit at start with the LastFight rule.
    Checks that the rule applies only once and only to a driver that has the level."""
    parts = SimpleNamespace(levels=SimpleNamespace(later=SimpleNamespace(
        LEVELS={last_fight.LEVEL: {"goals": StandInDriver.goals}})))
    kind = with_rules(StandInDriver, parts, (LastFight,))
    assert issubclass(kind, LastFight) and with_rules(kind, parts, (LastFight,)) is kind, "left out, or added twice"
    parts.levels.later.LEVELS = {}
    assert with_rules(StandInDriver, parts, (LastFight,)) is StandInDriver, "added to a driver that has no such level"
    return kind(start)


@check
def driven_crawl():
    """Pushed under the hall's walkway the unit goes to the space's opening and jumps up there; above it, and at another goal,
    the driver walks as it does."""
    for speed, limits, expected in ((last_fight.WALKWAY_PER_TICK, last_fight.WALKWAY_PUSH_LIMITS, [4, 7, 12]),
                                    (last_fight.RING_PER_TICK, last_fight.RING_PUSH_LIMITS, [10, 15, 24])):
        distances = (0.0, speed * (expected[1] + 0.75), 10.0)
        assert [last_fight.push_ticks(d, speed, limits) for d in distances] == expected
    d = unit_at((-4.4, 173.0, 22.5))
    pushes, tick = [], 0

    def push(pos, fw, to, ticks, tick, why, jump=False, pace=1.0):
        """Record the push and move the unit at its crawling speed."""
        pushes.append((jump, to))
        d.step(to, last_fight.WALKWAY_PER_TICK * ticks, PUSH_STOP_DISTANCE)

    d.push = push
    while tick < 400 and not (pushes and pushes[-1][0]):
        d.later_walk(0.0, tick, {}, tuple(d.at), (0.0, 1.0, 0.0), last_fight.GUARDS)
        tick += FIGHT_SAMPLE_TICKS
    assert pushes[-1] == ("crouched", (-3.3, 176.2, 22.5)) and math.dist(d.at[:2], (-4.85, 176.2)) < 1.6, (pushes[-3:], d.at)
    before = len(pushes)
    d.later_walk(0.0, tick, {}, tuple(d.at), (0.0, 1.0, 0.0), last_fight.GUARDS)
    assert len(pushes) == before and "walk hall15" not in d.lines, "the jump does not go on to its end"
    d.later_walk(0.0, tick + 300, {}, (-4.4, 173.0, 24.0), (0.0, 1.0, 0.0), last_fight.GUARDS)
    d.later_walk(0.0, tick + 300, {}, (-4.4, 173.0, 22.5), (0.0, 1.0, 0.0), 12045)
    assert d.lines[-2:] == ["walk hall15", "walk 12045"], d.lines
    return "out by the opening after %d pushes" % before


def opponent(place):
    """The driver's list of enemies with only the last opponent in it."""
    return [Actor(0, last_fight.CHIEF, 7, tuple(place))]


def look_on_floor(d, tick, foe):
    """One sample on the round floor with the last opponent at FOE: whether the unit fires."""
    d.s["actors"], pos = opponent(foe), tuple(d.at)
    assert not d.shield(0.0, tick, pos, (0.0, 1.0)), "the driver's own way back is used"
    if d.fight(0.0, tick, pos, (0.0, 1.0)):
        return True
    d.later_walk(0.0, tick, {}, pos, (0.0, 1.0, 0.0), last_fight.HALL)
    return False


def globals_of(window=0, enough=0, over=0):
    """The level's globals that the fight goes by."""
    return {last_fight.WINDOW: window, last_fight.ENOUGH: enough, last_fight.OVER: over}


@check
def driven_last_fight():
    """On the round floor the unit keeps on the outer ring and regains its lead between firing windows.
    It fires only in an open window, out of arm's reach. The test holds the window counter at 40 in each interval."""
    d, foe = unit_at((-19.5, 196.5, 21.0)), [-25.5, 197.0, 21.0]
    near, out, fired, should = [], [], [], []
    first_open, first_close = 1500, 1560
    second_open, second_close, enough_damage = 2400, 2460, 2436
    # The unit stops to fire. Allow 140 ticks after the first window to regain its lead.
    resume_pursuit_check = first_close + 140
    for tick in range(0, 3000, FIGHT_SAMPLE_TICKS):
        # The second firing window closes early when the script signals enough damage.
        in_window = first_open <= tick < first_close or second_open <= tick < second_close
        d.s["told"] = globals_of(40 if in_window else 0, int(tick >= enough_damage))
        if last_fight.window(d.s) and math.dist(foe[:2], d.at[:2]) >= last_fight.TOUCH:
            should.append(tick)
        if look_on_floor(d, tick, foe):
            fired.append(tick)
        gap = math.dist(foe[:2], d.at[:2])
        for k in (0, 1):
            foe[k] += (d.at[k] - foe[k]) / max(gap, 0.01) * min(gap, PURSUIT_PER_TICK * FIGHT_SAMPLE_TICKS)
        if tick < first_open or resume_pursuit_check < tick < second_open:
            near.append(gap)
        out.append(last_fight.out_of(d.at))
    assert fired == should and len(fired) >= 3, (fired, should)
    assert min(near) > 2.5 and 8.4 < min(out) and max(out) < 11.0, (min(near), min(out), max(out))
    assert d.o is StandInDriver.o, "the driver's own distances did not come back"
    return "never nearer than %.1f to an opponent that ran after it (sampled pursuit intervals), " \
        "%.1f to %.1f from the middle; %d samples of fire" % (min(near), min(out), max(out), len(fired))


@check
def ring_way_round():
    """Walk the ring in both directions, jumping just before each block.
    Keep moving in the same direction when the opponent crosses the unit's radial line. Reverse when
    the opponent is more than 12 but less than 150 degrees ahead. At the wall, move outwards first."""
    first_block, block_spacing = 40.0, 90.0  # expected angles in degrees around the ring
    ring, round_to = last_fight.ring_place, last_fight.round_to
    # Across zero degrees and at the half-turn tie, head toward the destination.
    assert round_to(ring(-1.0), ring(1.0), False)[1] == 1.0
    assert round_to(ring(0.0), ring(180.0), False)[1] == -1.0
    for side in (1.0, -1.0):
        at, jumps = 0.0, []
        for _ in range(200):
            to, way, over = round_to(ring(at), ring(at - side * 60.0), True, side)
            went = angle_change(0.0, (bearing(last_fight.MIDDLE, to) - at) * side)
            assert way == side and went > 0.0, (at, to, way)
            if over:
                jumps.append(at % block_spacing)
            at += side * (went if over else min(went, 4.0))
        assert abs(at) > 700.0 and len(jumps) >= 7, (at, jumps)
        for jump in jumps:
            ahead = (first_block - jump) * side % block_spacing
            assert 3.0 < ahead < 13.1, (at, jumps, jump, ahead)
    ways, way = [], 0.0
    for offset in (1, -1) * 3:
        way = round_to(ring(first_block), ring(first_block + offset, 5.0), True, way)[1]
        ways.append(way)
    assert len(set(ways)) == 1 and round_to(ring(first_block), ring(70.0), True, 1.0)[1] == -1.0, ways
    foot = ring(0.0, 8.75)
    to = round_to(foot, ring(-30.0), True, 1.0)[0]
    assert to[0] - foot[0] > abs(to[1] - foot[1]), to


@check
def ring_shots():
    """Check which shots reach the opponent through the openings and which hit a wall, pillar or block.
    Among openings far enough from the opponent, prefer a clear shot in range, then the closest as seen from above."""
    ring, gate, shut = last_fight.ring_place, last_fight.ring_place(31.0), last_fight.ring_place(0.0)
    for start, to, reaches in ((gate, (-25.5, 199.5, 21.0), True), (shut, (-24.0, 198.0, 21.0), False), (ring(50.0), gate, False),
                               (ring(60.0), ring(80.0), True)):
        assert last_fight.clear(start, to) == reaches, (start, to)
    assert last_fight.post(shut, (-26.0, 205.0, 21.0)) == ring(301.0) and last_fight.post(shut, (-29.0, 190.0, 21.0)) == gate
    near, behind = ring(211.0), (-28.2, 195.7, 21.0)        # (a pillar stands between these two)
    assert not last_fight.clear(near, behind) and last_fight.post(near, behind) == gate


def walker(at):
    """Return a stationary unit at angle at (degrees) and its log of (jump, destination) pushes."""
    d, pushes = unit_at(last_fight.ring_place(at)), []
    d.push = lambda pos, fw, to, ticks, tick, why, **more: pushes.append((bool(more.get("jump")), to))
    d.s["told"] = globals_of()
    return d, pushes


# The checkpoint's ledge at the door's goal
LEDGE = -7.0, 196.0, 22.7
# At the opening the unit waits through STILL ticks for a distant opponent to move.
# Check the first sighting and one tick to either side of STILL.
SEEN = 5400
STILL_WAITS, WAITED = SEEN + last_fight.STILL - 1, SEEN + last_fight.STILL + 1


def waiting_at_the_opening():
    """The unit at the opening, its log of pushes, and the place of an opponent far off that stands still."""
    return (*walker(-59.0), (-35.0, 206.0, 21.0))


@check
def last_fight_wait_and_search():
    """Check that waiting for the opponent to move leaves the search warning in place.
    Resetting the walk clears the warning and restarts the wait."""
    d, pushes, foe = waiting_at_the_opening()
    d.s["no_way_said"] = True
    look_on_floor(d, SEEN, foe)
    assert d.s["no_way_said"] is True and not pushes
    d.reset_walk()
    look_on_floor(d, WAITED, foe)
    assert "no_way_said" not in d.s and not pushes


@check
def last_fight_stop_reasons():
    """What the unit says as it leaves the fight. On the floor with the window closed and the opponent in the readings,
    nothing hurts the opponent. With the window open, the opponent is too near if within reach or absent from the
    readings. On the ledge there is no place for a fight."""
    d, _ = walker(0.0)
    pos, ahead, reasons = tuple(d.at), (0.0, 1.0), []
    d.fight_end = lambda tick, why: reasons.append(why)
    d.s["actors"] = opponent(pos)
    assert not d.fight(0.0, 1, pos, ahead)
    d.s.update(told=globals_of(window=1), actors=[])
    assert not d.fight(0.0, 2, pos, ahead)
    d.s["goal"] = d.goals.index(last_fight.DOOR)
    assert not d.fight(0.0, 3, LEDGE, ahead)
    assert reasons == ["nothing hurts it now", "it is too near", "no place for one"], reasons


@check
def driven_last_fight_far():
    """Checks how the driver tries to draw out a distant opponent.
    It requests a jump over the block on the way to the opening, waits at the opening and requests a move
    closer if the opponent stays still."""
    waiting, waiting_pushes, foe = waiting_at_the_opening()
    d, pushes = walker(-46.0)
    look_on_floor(d, 5000, foe)
    assert len(pushes) == 1 and pushes[0][0] and math.dist(pushes[0][1], last_fight.ring_place(-63.0)) < 0.1, pushes
    look_on_floor(waiting, SEEN, foe)
    look_on_floor(waiting, STILL_WAITS, foe)
    assert not waiting_pushes, waiting_pushes
    look_on_floor(waiting, WAITED, foe)
    assert len(waiting_pushes) == 1, waiting_pushes
    assert math.dist(waiting_pushes[0][1][:2], foe[:2]) < math.dist(waiting.at[:2], foe[:2]), waiting_pushes


@check
def driven_last_fight_held():
    """Held by something the mesh does not show, the unit jumps at it twice, then goes the other way round."""
    d, pushes = walker(-108.0)
    for tick in range(6000, 6240, FIGHT_SAMPLE_TICKS):
        look_on_floor(d, tick, last_fight.ring_place(-75.0, 6.0))
    ways = [(jump, math.copysign(1.0, angle_change(-108.0, bearing(last_fight.MIDDLE, to)))) for jump, to in pushes]
    first = ways[:ways.index((False, 1.0))]
    assert [jump for jump, _ in first].count(True) == 2 and all(way == -1.0 for _, way in first), ways


@check
def driven_last_fight_left():
    """Resume normal walking when the opponent disappears or the script ends the fight.
    On the checkpoint ledge at the door goal, skip the usual wait, fight and retreat near the guards.
    Check that the driver still handles other goals and positions."""
    d, foe, ahead = unit_at((-19.5, 196.5, 21.0)), (-14.0, 197.0, 22.7), (0.0, 1.0)
    for actors, over in (([], 0), (opponent(foe), 1)):
        d.s["actors"], d.s["told"], d.lines[:] = actors, globals_of(over=over), []
        d.later_walk(0.0, 3000, {}, tuple(d.at), (0.0, 1.0, 0.0), last_fight.HALL)
        assert d.lines == ["walk last15"], d.lines
    d.s["actors"], d.s["told"], above = opponent(foe), globals_of(), (-11.0, 197.0, 22.7)
    assert d.fight(0.0, 1, above, ahead) and d.shield(0.0, 1, above, ahead)
    d.s["restored"] = {"tick": 0, "n": 2}
    assert d.restored(0.0, 1, LEDGE), "it stands at any other goal"
    d.s["goal"] = d.goals.index(last_fight.DOOR)
    assert not d.restored(0.0, 1, LEDGE) and "restored" not in d.s, "it stood by the guards"
    d.s["actors"] = [Actor(0, 104, 7, (-9.0, 196.0, 22.7))]
    assert not d.fight(0.0, 1, LEDGE, ahead) and not d.shield(0.0, 1, LEDGE, ahead)
    assert d.shield(0.0, 1, (-2.0, 196.0, 23.1), ahead), "past the ledge the driver is its own again"
