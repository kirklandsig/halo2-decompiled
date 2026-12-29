"""The driver's aim by the game's own rule for the look stick, its fire on the move, and the trigger."""
import math
import struct

from driver import aim, levels, look, objects, shooting
from driver.enemies import Actor
from driver.levels import level7
from driver.watches import Vitality
from tests.common import EVEN_LOOK, ORIGIN, check, load_drive, walk_of
from tests.worlds import ToyAim

CURVE = [0.0, 0.1, 0.2, 0.4, 0.7, 1.0]
READS = {look.COUNT: 6, look.RAMPS[0]: struct.pack("<3f", 0.875, 0.5, 2.0),
         look.RAMPS[1]: struct.pack("<2f", 0.25, 1.5), look.SPEED: struct.pack("<2f", 100.0, 50.0),
         look.CURVE[0]: struct.pack("<4f", *CURVE[:4]),
         look.CURVE[1]: struct.pack("<4f", *CURVE[4:], float("nan"), 9.0)}  # NaN and 9.0 follow the last curve point.


# ---- the rule


@check
def look_rule_read():
    """The rule from its reads: the curve's 6 values out of 8 read, the threshold, the ramps and the speeds. None where
    one of them is not read."""
    assert all(w in load_drive().WATCHES for w in look.READS)
    rule = look.Look.read(READS)
    assert rule and len(rule.curve) == 6 and rule.threshold == 0.875 and rule.ramps == ((0.5, 2.0), (0.25, 1.5)), rule
    for v, share in ((0.0, 0.0), (0.5, 0.3), (1.0, 1.0)):
        assert abs(rule.share(v) - share) < 1e-6, v
    for k in READS:
        assert look.Look.read({a: b for a, b in READS.items() if a != k}) is None, k
    assert look.Look.read({}) is None and look.Look.read(dict(READS, **{look.COUNT: 40})) is None


@check
def look_curve_groups():
    """Take exactly the advertised points, including a partial last group. Reject missing or invalid points."""
    for n in range(2, look.POINTS + 1):
        points = list(range(n))
        reads = dict(READS)
        reads[look.COUNT] = n
        for i in range(0, n, 4):
            last = look.CURVE[i // 4]
            reads[last] = points[i:i + 4]
        tail = reads[last]
        packed = struct.pack("<%df" % len(tail), *tail)
        for group in (tail, tail + [math.nan], tuple(tail), packed, bytearray(packed)):
            reads[last] = group
            assert look.Look.read(reads).curve == points, (n, group)
        for bad in (tail[:-1], tail[:-1] + [math.nan], packed[:-1], None, 0):
            reads[last] = bad
            assert look.Look.read(reads) is None, (n, bad)


@check
def look_curve_retry():
    """A live read can recover on the second try. Read the partial group only once."""
    class LiveReads:
        def __init__(self):
            self.groups = []

        def get(self, key):
            if key in look.CURVE:
                self.groups.append(key)
                if len(self.groups) == 1:
                    return None
            return READS.get(key)

    reads = LiveReads()
    assert look.Look.read(reads) is not None
    assert reads.groups == [look.CURVE[0], look.CURVE[0], look.CURVE[1]], reads.groups


@check
def look_rule_turns():
    """Check how far a stick push turns the view.
    At full horizontal deflection, the speed rises steadily from 100 to 200 degrees a second over
    the first half second. Check that a push on both axes produces both requested angles within
    the allowed error after the game applies its stick rules."""
    rule = look.Look.read(READS)
    for (axis, v, *times), degrees in (((0, 1.0, 0.5), 75.0), ((0, 1.0, 1.0), 175.0), ((0, 1.0, 0.5, 0.5), 100.0),
                                       ((1, 0.8, 1.0), 35.0)):
        assert abs(rule.turn(axis, v, *times) - degrees) < 1e-6, (axis, v, times)
    for want in ((90.0, 0.0), (10.0, -6.0), (-3.0, 20.0), (170.0, 10.0), (0.0, -40.0)):
        v, seconds = rule.push(*want, 0.12)
        for k, got in enumerate(ToyAim.stretched(*rule.stick(*v))):
            turned = math.copysign(rule.turn(k, got, seconds), got)
            # (the hold's threshold is a step in what a push turns: a turn that falls into it goes a tenth too far)
            assert abs(turned - want[k]) < 0.12 * abs(want[k]) + 0.3, (want, v, got, turned)


def check_pad_timing(drive):
    """Check mixed delays and a drop that cancels a pending release when the next frame applies the steps."""
    for fps, delay in ((15, 2.0), (60, 1.0)):
        pad = ToyAim(drive, 0, fps=fps)
        pad.send(["+0.5 down right-trigger", "+30t up right-trigger"])
        pad.schedule_lines(1.0)
        pad.apply_due_steps(1.5)
        assert pad.trigger and pad.steps == [(1.5 + delay, 2, ["up", "right-trigger"])]
        pad.send(["+0 drop", "+0 stick right 1 0"])
        pad.schedule_lines(2.0)
        pad.apply_due_steps(4.0)
        assert pad.trigger and pad.stick == (1.0, 0.0) and not pad.steps
        assert pad.told == [(1, 1.5), (3, 4.0), (4, 4.0)]


@check
def aim_in_a_made_up_fight():
    """Check how long the driver keeps a walking target in sight and fires at it.
    Over eight fights, the driver aims at the target with the trigger held for more than 40 percent
    of the time on average. The same holds when the view turns at half speed near the target."""
    drive, frames = load_drive(), aim.FRAMES
    check_pad_timing(drive)

    def shares(**how):
        got = [ToyAim(drive, seed, **how).fight_shares() for seed in range(8)]
        return [sum(g[k] for g in got) / len(got) for k in (0, 1)]
    aim.FRAMES = -0.5       # (in the made-up fight a step made turns the view in the same frame)
    try:
        on_target, firing_on_target = shares()
        slowed_on_target, slowed_firing_on_target = shares(slow=0.5)
    finally:
        aim.FRAMES = frames
    assert on_target > 0.45 and firing_on_target > 0.4 and slowed_firing_on_target > 0.4, (
        [on_target, firing_on_target], [slowed_on_target, slowed_firing_on_target])


# ---- on the move

PASSING_SHOTS_GOAL = 4030   # Level 7 allows firing on the move here.
PUSH = {"t0": 100, "n": 20, "target": (9.0, 0.0, 0.0)}          # a push ahead that is under way


def on_the_move(**state):
    """A driver whose push ahead is under way, with an enemy on its left that sees the unit, and what it sends."""
    drive, sent = load_drive(), []
    d = drive.Driver(lambda lines: sent.extend(l.replace("-0.000", "0.000") for l in lines), lambda: "",
                     lambda text: None, [], drive.parse_opts([]))
    d.look, d.now = look.Look(ToyAim.CURVE, ToyAim.THRESHOLD, ToyAim.RAMPS, ToyAim.SPEED), 5.0
    d.s.update(origin=ORIGIN, start_facing=0.0, team=1, goal=0, passed=[], view=(0.0, -3.6), rounds=(60, 0), pending=dict(PUSH),
               actors=[Actor(3, 60, 3, (0.0, 4.0, 0.0), 2, 2.0)])
    d.s.update(state)
    return d, sent


@check
def fire_on_the_move():
    """The view turns to the enemy while the feet keep their way in the world. The trigger is held once the view is on
    the enemy, and let go when no enemy is left. Meanwhile the walk does not turn the view (face)."""
    d, sent = on_the_move(tilt={}, turn={})
    assert d.moving(106, ORIGIN) and sent[0] == "+0 drop" and "+0 stick left 0.000 1.000" in sent, sent
    assert "tilt" not in d.s and "turn" not in d.s and d.s["moving_at"] == 106
    turn = [l for l in sent if l.startswith("+0 stick right")]
    assert len(turn) == 1 and float(turn[0].split()[3]) < -0.9 and sent[-1].endswith("stick left 0 0"), sent
    assert not any("trigger" in l for l in sent), sent
    del sent[:]
    d.s["view"], d.now = (90.0, -3.6), 6.5              # (the push before is long over)
    assert d.moving(110, ORIGIN) and "+0 stick left 1.000 0.000" in sent, sent
    assert "+0 down right-trigger" in sent and d.s["trigger"], sent
    assert not d.face((9.0, 0.0, 0.0), ORIGIN, (0.0, 1.0, 0.0), 111)
    del sent[:]
    d.s["actors"], d.now = [], 9.0
    assert not d.moving(124, ORIGIN) and sent == ["+0 up right-trigger"] and not d.s["trigger"], sent


@check
def nobody_far_below_while_the_view_levels():
    """While the view goes back to level an enemy far above or below gets no shot in passing: each aim at it would tilt
    the view anew, and the walk would wait for ever. One on the unit's own level gets it, even one that is farther off,
    as any of them does otherwise."""
    leveling = {"t0": 100, "n": 3, "from": -60.0, "since": 100, "k": 1}
    level, below, above = (4.0, 0.0, 0.0), (1.0, 0.0, -1.5), (1.0, 0.0, 2.5)
    for place, tilt, shot in ((level, leveling, True), (below, leveling, False), (above, leveling, False),
                              (below, None, True), (above, None, True)):
        foe = Actor(3, 60, 3, place, 2, 2.0)
        d, _ = on_the_move(actors=[foe], **({"tilt": dict(tilt)} if tilt else {}))
        assert d.passing_target(106, ORIGIN, {}) == (foe if shot else None), (place, tilt)
    foes = [Actor(k, 60, 3, place, 2, 2.0) for k, place in enumerate((below, level))]
    for tilt, chosen in ((None, foes[0]), (leveling, foes[1])):
        d, _ = on_the_move(actors=foes, **({"tilt": dict(tilt)} if tilt else {}))
        assert d.passing_target(106, ORIGIN, {}) == chosen, tilt


@check
def feet_on_the_move():
    """Check that the driver keeps moving in the same world direction as the view turns.
    Measure the movement after removing the game's dead zone from each stick axis."""
    for view in (15.0, 30.0, -50.0, 80.0, 110.0):
        d, sent = on_the_move(view=(view, -3.6))
        assert d.moving(106, ORIGIN)
        right, ahead = next(walk_of(*l.split()[3:]) for l in sent if l.startswith("+0 stick left"))
        assert abs(math.degrees(math.atan2(right, ahead)) - view) < 0.5, (view, sent)


@check
def view_stops_with_the_target():
    """The one aimed at is gone while the view still turns to it: the look stick is let go, or the walk's next push
    would lead off beside its way. Once, and not when that turn is over or another has begun."""
    for later, more, stops in ((0.2, {}, True), (3.0, {}, False), (0.2, {"turn": {"t0": 108, "n": 9}}, False)):
        d, sent = on_the_move()
        assert d.moving(106, ORIGIN)
        del sent[:]
        d.now += later
        d.s.update(actors=[], **more)
        for tick in (109, 112):
            assert not d.moving(tick, ORIGIN) and sent == ["+0 stick right 0 0"] * stops, (later, more, sent)


@check
def no_fire_on_the_move():
    """Check that the driver skips shots in passing during a fight or a move marked careful.
    The driver marks jumps and slow moves as careful. It also skips allies and enemies that cannot
    see the unit. On routes beside an edge, turning to shoot could steer the unit off the edge."""
    for state in ({"pending": dict(PUSH, careful=True)}, {"fight": {"on": True}},
                  {"actors": [Actor(3, 60, 3, (0.0, 4.0, 0.0), 0, 2.0)]}, {"actors": [Actor(3, 60, 1, (0.0, 4.0, 0.0), 3, 2.0)]}):
        d, sent = on_the_move(**state)
        assert not d.moving(106, ORIGIN) and not sent, (state, sent)
    for name in levels.NO_PASSING_SHOTS:
        d, sent = on_the_move(level=7, goal=level7.GOALS.index(name), actors=[Actor(3, 60, 4, (0.0, 4.0, 0.0), 2, 2.0)])
        assert d.goal == name and not d.moving(106, ORIGIN) and not sent, (name, sent)
        d.s["goal"] = level7.GOALS.index(PASSING_SHOTS_GOAL)
        assert d.moving(106, ORIGIN) and sent, name


@check
def weapon_changed_on_the_move():
    """Check that the driver switches from an empty weapon to one with rounds.
    After the game returns to an earlier tick, a recorded switch at a later tick blocks another
    switch. Check that set_back clears that record so the driver can switch again."""
    change = "+0 press y-button 4t"
    d, sent = on_the_move(rounds=(0, 40))
    assert not d.moving(106, ORIGIN) and sent == [change], sent
    d, sent = on_the_move(rounds=(0, 40), swapped=5000)
    d.moving(106, ORIGIN)
    assert change not in sent, sent
    d.s["max_tick"] = 5100
    d.set_back(5.0, 106, ORIGIN)
    assert "swapped" not in d.s and not d.moving(107, ORIGIN) and change in sent, sent


# ---- feet and trigger


@check
def up_to_one_for_a_blow():
    """Check that the driver approaches a nearby enemy for a melee attack when both weapons are empty,
    even with the shield nearly gone. With ammunition left, the driver does not make that approach."""
    for rounds, up in (((0, 0), True), ((60, 0), False)):
        d, sent = on_the_move(rounds=rounds, pending=None, actors=[Actor(3, 60, 3, (1.4, 0.0, 0.0), 2, 0.7)],
                              vitality=Vitality(30.0, 70.0, 1.0, 0.1), hit_at=95, trail=[(-3.0, 0.0, 0.0), ORIGIN])
        f = d.s["fight"] = dict(on=True, since=90, bursts=2, harm=0.0, dry=3, pushes=1, none=0, at_it=0, blows=0,
                                steps=0, dodges=0)
        d.s.update(tilt={}, turn={})
        d.aim_and_fire(f, 100, ORIGIN, 0.0, -3.6, 1.4, d.s["actors"][0], d.s["actors"])
        assert "tilt" not in d.s and "turn" not in d.s
        feet = [float(l.split()[4]) for l in sent if l.startswith("+0 stick left") and not l.endswith(" 0 0")]
        assert (bool(feet) and feet[-1] > 0.9) == up, (rounds, sent)


@check
def trigger_pulled_or_held():
    """A weapon that fires once a pull is pulled as fast as it can fire, with samples four ticks apart, and let go of
    for PULL_UP ticks between pulls. Any other is held."""
    for pull in (None, 7, 11):
        d, _ = on_the_move(weapon=7, rounds=(60, 0), in_hand=objects.Make(True, False, pull))
        kept, line = {}, {}
        for tick in range(100, 200, 4):
            line = dict((at, what) for at, what in line.items() if at < tick)
            line.update((tick + at, what.split()[0]) for at, what in d.trigger(kept, tick, 0))
        downs, was = [], "up"
        for tick in range(100, 200):
            now = line.get(tick, was)
            if now == "down" and was != "down":
                downs.append(tick)
            was = now
        assert d.single() == bool(pull) and downs == list(range(100, 200, pull or 100)), (pull, downs)
        assert not pull or line[100 + pull - shooting.PULL_UP] == "up", line


@check
def trigger_let_go():
    """Dropping the lines to come without a new trigger command lets a held trigger go."""
    d, sent = on_the_move(trigger=True)
    d.send(["+0 drop", "+0 stick left 0 0"])
    assert sent == ["+0 drop", "+0 up right-trigger", "+0 stick left 0 0"] and not d.s["trigger"], sent


@check
def turn_limits():
    """Look.seconds_to_turn gives the duration at full deflection, Look.deflection the deflection for a given time.
    Each is exact in the middle of its range, and gives the range's end for a turn that is too far."""
    assert EVEN_LOOK.seconds_to_turn(0, 25, most=0.5) == 0.25
    assert EVEN_LOOK.seconds_to_turn(0, 51, most=0.5) == 0.5
    assert EVEN_LOOK.deflection(0, 50, 1) == 0.5
    assert EVEN_LOOK.deflection(0, 101, 1) == 1.0
    assert EVEN_LOOK.push(0.0, 0.05, 0.12) == ((0.0, 0.0), 0.12)
