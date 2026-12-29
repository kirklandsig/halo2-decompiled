"""port/winplay/tests/test_aim.py: the aim of the level answer's fights: a weapon that climbs, the turn
of the view, the game's rule for the look stick. Start at level_climb, level_spin and rule_run, which play a fight for
the checks."""

import math
import re
import types

from winplay import geometry
from winplay.player import aim, common, fight, look
from winplay.tests.support import change, check, put_back
from winplay.tests.worlds import DeviceWorld, level_report_text
from winplay.tests.level_worlds import answer_of
from winplay.tests.fight_worlds import ClimbWorld, FightWatcher, FightWorld, RuleWatcher, RuleWorld, fire_world_run


@check
def look_reading_limits():
    """Clamp each axis's held time independently, and refuse a reading of the view if one of its two angles is NaN or as
    large as its limit, to either side."""
    player = aim.Aim()
    for value, expected in ((None, [0.0, 0.0]), ([], [0.0, 0.0]), ([math.nan, 2.0], [0.0, 2.0]),
                            ([-math.inf, math.inf], [0.0, 5.0]), ([-1.0, 5.1], [0.0, 5.0])):
        player.watch_value = lambda spec: value
        assert player.look_held() == expected, value
    yaw_limit, pitch_limit = 10.0, 1.6      # in radians: no view has angles so large
    for value in ([yaw_limit, 0.0], [0.0, -pitch_limit], [math.nan, 0.0], [0.0, math.nan]):
        player.watch_value = lambda spec: value
        assert player.look_now() is None, value


@check
def near_aim():
    """Wrap yaw at the back of the view and use the minimum horizontal distance for pitch."""
    side, up = aim.aim_offsets((0, 0, 0), (-0.1, 0, 0.3), -170.0, 10.0)
    assert side == -10.0 and abs(up - 35.0) < 1e-6, (side, up)
    # The simulated target uses a closer minimum range than the player's aim calculation.
    world = FightWorld([0, 0, 0], {}, (), foe=(-0.1, 0, 0.2), yaw=-170.0)
    world.pitch = 10.0
    side, up, away = world.aim_off()
    assert side == -10.0 and abs(up - 35.0) < 1e-6 and away == 0.2, (side, up, away)


@check
def level_climb():
    """Checks that compensating for the rise of the view during bursts improves the hit rate and ends the fight sooner.
    The aim drops by half the rise estimated from earlier bursts. With the trigger released, the look stick brings
    the view down over as many reads as needed, up to FIGHT_TILT. Tilts while firing do not affect stick calibration.

    The test checks small aim corrections even though the turn rate grows with the square of stick travel past
    the dead zone. It checks that the full-stick turn rate is learned separately."""
    go = lambda **kw: fire_world_run(watcher=FightWatcher, kind=ClimbWorld, foe_until=1e9, fight=True, hit=0.03,
                                     foe=(0.5, 5.2, 1.0), limit=200.0, **kw)
    w, lv = go()
    with put_back():
        change(FIGHT_TILT=common.DEVICE_TURN_READS, CLIMB_MOST=0.0)
        w2, lv2 = go()
    assert w.foe_gone is not None and w.deaths == 0 and w.hits >= 0.7 * w.fired and max(lv.climbs.values()) >= 4.0, (
        w.foe_gone, w.deaths, w.hits, w.fired, lv.climbs)
    assert w2.hits < 0.5 * w2.fired and (w2.foe_gone is None or w2.foe_gone > w.foe_gone + 10.0), (
        w2.foe_gone, w2.hits, w2.fired)
    # what the tilts that fire teach: nothing, whatever way the view went meanwhile
    lv3 = answer_of(w, FightWatcher)
    here = lambda up: {"point": [0.0, 0.0, 1.6], "unit centre": [0.0, 0.0, 1.0],
                       "direction": [math.cos(math.radians(up)), 0.0, math.sin(math.radians(up))]}
    was = lv3.pitch_rate, lv3.pitch_sign, lv3.pitch_deflect
    push = {"kind": "tilt", "note": "the level: x", "began": 1.0, "ended": 1.5, "line": None, "notes": 1, "reads": 6,
            "want": -20.0, "before": here(20.0)}
    lv3.judge(None, dict(push, fired=True), here(26.0), 2.0)
    assert (lv3.pitch_rate, lv3.pitch_sign, lv3.pitch_deflect) == was, (lv3.pitch_rate, lv3.pitch_sign)
    lv3.judge(None, push, here(8.0), 2.0)
    assert abs(lv3.pitch_rate - (0.5 * was[0] + 1.0)) < 0.01 and lv3.pitch_sign == was[1], lv3.pitch_rate
    # a big turn has the stick right over, whose rate is learnt apart from the usual one's
    fast = 0
    for row in lv.rows:
        if "the fight, a turn" in row["what"]:
            angle = re.search(r"\((\d+) degrees", row["what"])
            if angle and int(angle.group(1)) >= common.LEVEL_TURN_FAST:
                fast += 1
    assert fast and lv.turn_fast is not None and lv.turn_fast > 1.5 * lv.turn_rate, (fast, lv.turn_fast, lv.turn_rate)
    return "the enemy gone at %.0f s, %d of %d reads of fire told; without the rule %s, %d of %d" % (
        w.foe_gone, w.hits, w.fired, "never" if w2.foe_gone is None else "at %.0f s" % w2.foe_gone, w2.hits, w2.fired)


class SpunWorld(ClimbWorld):
    """Simulate a weapon with no climb and a look stick that speeds up during a long horizontal turn.
    Each read counts the horizontal stick setting before it applies new commands. After six consecutive
    readings at full horizontal deflection, either axis at full deflection turns 2.1 times as fast."""

    FULL_DEFLECTION = 0.99

    def __init__(self, *args, **world):
        ClimbWorld.__init__(self, *args, climb=0.0, **world)
        self.full_yaw_reads = 0

    def look_part(self, v):
        fast = abs(v) >= self.FULL_DEFLECTION and self.full_yaw_reads >= 6
        return ClimbWorld.look_part(self, v) * (2.1 if fast else 1.0)

    def read(self):
        full = abs(self.sticks["right"][0]) >= self.FULL_DEFLECTION
        self.full_yaw_reads = self.full_yaw_reads + 1 if full else 0
        ClimbWorld.read(self)


@check
def level_spin():
    """Check that the unit defeats an enemy behind it in at most three turns with the look stick fully over.
    The turn speeds up and can pass 180 degrees. The rule gives later reads more weight and can recognize
    a long turn even when the shortest angle points the other way.

    In a separate calculation, the rule brings an enemy 138 degrees off target to less than 40 degrees
    off target in at most two turns. Without the rule, the calculation reaches its limit of eleven turns."""
    w, lv = fire_world_run(watcher=FightWatcher, kind=SpunWorld, foe_until=1e9, fight=True, foe=(-1.4, 0.3, 1.0),
                           turn=-10.0, shield=0.03, body=0.01, limit=120.0)
    turns = [q for q in lv.rows if "the fight, a turn" in q["what"]]
    assert w.foe_gone is not None and w.deaths == 0 and len(turns) <= 3 and lv.turn_fast is not None and \
        6.0 <= lv.turn_fast <= 14.0, (w.foe_gone, len(turns), lv.turn_fast)

    def swings(late, turned):
        """Return the number of turns needed to bring an enemy from 138 degrees off target to under 40 degrees.
        Stop after eleven attempts. LATE is the FAST_LATE that the player plans by, and TURNED how it estimates a finished turn.
        The view itself turns as measured for one player, whatever LATE is: 10.7 degrees a read, and 2.1 times that after five
        reads."""
        off_by, rate, n = 138.0, 7.5, 0
        with put_back():
            change(FAST_LATE=late)
            while abs(off_by) >= common.LEVEL_TURN_FAST and n < 11:
                reads = max(1, min(fight.FIGHT_TURN, int(round(look.fast_reads(off_by, rate)))))
                went = 10.7 * (min(reads, 5) + 2.1 * max(0, reads - 5)) * (1 if off_by > 0 else -1)
                got = geometry.off(0.0, went)
                rate = 0.5 * rate + 0.5 * turned(got, off_by, reads, rate) / look.fast_weight(reads)
                off_by, n = geometry.off(0.0, off_by - went), n + 1
        return n
    now_, before = swings(look.FAST_LATE, look.fast_turned), swings(1.0, lambda got, want, reads, rate: abs(got))
    assert now_ <= 2 and before >= 11, (now_, before)
    assert look.fast_turned(-125.0, 130.0, 14, 8.9) == 235.0 and look.fast_turned(-10.0, 130.0, 4, 8.9) == 10.0 and \
        look.fast_turned(120.0, 130.0, 9, 10.0) == 120.0
    assert abs(look.fast_weight(14) - 23.9) < 1e-6 and abs(look.fast_reads(239.0, 10.0) - 14.0) < 1e-6 and \
        look.fast_reads(40.0, 10.0) == 4.0
    return "the enemy behind gone at %.0f s after %d turns; one 138 degrees off in view after %d, without the rule not " \
        "after %d" % (w.foe_gone, len(turns), now_, before)


@check
def level_look_slow():
    """Check that the unit keeps its aim and defeats the enemy when frames come 0.2 seconds apart.
    The game holds the stick for a whole frame, so each push lasts at least three frames. With that
    minimum the view is on target in over 80 percent of reads. With the short pushes used at a faster
    pace the view turns too far, stays on target in under 20 percent of reads and the enemy survives."""
    got = []
    for frames in (common.LOOK_LEAST_FRAMES, 0):
        with put_back(DeviceWorld):
            DeviceWorld.FRAME = 0.2
            change(LOOK_LEAST_FRAMES=frames)
            w, lv = fire_world_run(watcher=RuleWatcher, kind=RuleWorld, foe_until=1e9, fight=True, hit=0.02, climb=0.4,
                                   foe=(0.5, 5.2, 1.0), reach=5.0, shield=0.05, body=0.02, limit=80.0, read_every=0.2)
        got.append((w.foe_gone, lv.tracks[1] / max(1, lv.tracks[0])))
    (gone, on), (never, off_it) = got
    assert gone and on > 0.8 and never is None and off_it < 0.2, got
    return "the view on it in %.0f%% of the reads, not %.0f%%; gone at %.0f s" % (100 * on, 100 * off_it, gone)


@check
def look_rule_push():
    """The game's rule for the look stick turns the view by what a push was made for, on one axis and on both; it is not used
    where one of its required settings is not read."""
    w = RuleWorld([0.0, 0.0, 1.6], {}, (9,))
    rule = look.read_look(lambda q: RuleWatcher(w).value((q,)))
    assert rule is not None and rule.speed_at_target == 0.6 and rule.curve == w.CURVE, rule
    for side, up in ((40.0, 0.0), (-7.0, 3.0), (90.0, -12.0), (2.0, 30.0)):
        v, long = rule.push(side, up, common.LOOK_LEAST)
        got = [math.copysign(rule.turn(k, abs(v[k]), long), v[k]) if v[k] else 0.0 for k in (0, 1)]
        assert abs(got[0] - side) < 0.3 and abs(got[1] - up) < 0.3 and long >= common.LOOK_LEAST, (side, up, v, long, got)
    x, y = rule.stick(0.5, -0.5)
    dead, speed = look.game_look.DEAD, look.our_spec(look.game_look.SPEED)
    assert abs(x + y) < 1e-9 and abs((x - dead) / (1.0 - dead) - 0.25) < 1e-6, (x, y)
    assert look.read_look(lambda q: None) is None and look.read_look(
        lambda q: [0.0, 0.0] if q == speed else RuleWatcher(w).value((q,))) is None


def rule_run(body=0.02, limit=120.0, rule=True, **kw):
    """A fight with an enemy that walks round, the aim by the game's RULE for the look stick or by one push after another: the
    world, the level answer, and how long after the fight's beginning the enemy was gone."""
    with put_back(DeviceWorld):
        DeviceWorld.FRAME = 0.05
        if not rule:
            aim.read_look = lambda value: None
        w, lv = fire_world_run(watcher=RuleWatcher, kind=RuleWorld, foe_until=1e9, fight=True, hit=0.02, climb=0.4,
                               foe=(0.5, 5.2, 1.0), reach=5.0, shield=0.05, body=body, limit=limit, read_every=0.1, **kw)
    return w, lv, since_begun(lv, w.foe_gone)


def since_begun(lv, second):
    """How long after the first fight's beginning a SECOND was, 1e9 for one that never came."""
    return second - lv.summary()["vitality"]["fights"][0]["run second"] if second else 1e9


@check
def level_look_rule():
    """Compare the game's look rule with aiming one push at a time at an enemy that walks in a circle.
    With the rule the first hit comes no later, a larger share of shots hit and the enemy dies sooner.
    The first push after the enemy is gone releases the trigger and the look stick, and the unit walks on to both volumes."""
    (a, la, gone), (b, lb, slower) = rule_run(), rule_run(rule=False)
    first = [since_begun(lv, w.first_hit_at) for w, lv in ((a, la), (b, lb))]
    part = [w.hits / max(1.0, w.fired) for w in (a, b)]
    assert la.problem is None and a.deaths == 0 and la.tracks[0] > 20 and not lb.tracks[0], (la.problem, a.deaths, la.tracks)
    assert gone < 0.7 * slower and part[0] > part[1] and first[0] <= first[1], (gone, slower, part, first, la.tracks)
    assert "right-trigger" not in a.downs and abs(a.sticks["right"][0]) < 0.01 and not la.tracked and \
        [p[0] for p in a.passed] == [9, 12], (a.downs, a.sticks, a.passed)
    text = level_report_text(la.summary(), la.rows)
    assert "the view kept on an enemy" in text and "by the game's look rule" in text, text
    return "the enemy gone in %.1f s (%s by one push after another); %d%% of the fire told, %d%% by the pushes; on it at %d of " \
        "%d reads" % (gone, "never" if slower > 1e6 else "%.1f s" % slower, 100 * part[0], 100 * part[1], la.tracks[1],
                      la.tracks[0])


@check
def level_look_late():
    """With a camera renewed only by a drawn picture, each 0.7 s, the look itself is read, from the control record, and the
    enemy is gone in time; by the camera alone the view swings past it for good."""
    w, lv, gone = rule_run(body=0.0, limit=60.0, late=0.7)
    assert gone <= 10.0 and lv.tracks[1] > 0.7 * lv.tracks[0] and lv.look_now() is not None, (gone, lv.tracks)
    w2, lv2, _ = rule_run(body=0.0, limit=60.0, late=0.7, record=False)
    assert w2.foe_gone is None and lv2.tracks[1] < 0.1 * lv2.tracks[0] and lv2.look_now() is None, (w2.foe_gone, lv2.tracks)
    return "gone in %.1f s" % gone


@check
def level_look_pulls():
    """Check that trigger pulls keep the weapon's firing pace while aim updates ten times a second.
    A single-shot weapon gets another pull sooner than a burst weapon. While tracking the enemy with
    ammunition available, the unit throws no grenade. Ending tracking cancels pending commands and
    releases the trigger and the look stick."""
    w = RuleWorld([0.0, 0.0, 1.6], {}, (9,), record=False)          # (the view is the one given here)
    lv, sent = answer_of(w, RuleWatcher), []
    lv._row = lambda *args: None
    pad = types.SimpleNamespace(made_lines={})
    assert lv.look_rule(50.0) is not None, "the rule is not read"

    def record_steps(pad, now, steps, note):
        """Keep the commands for the timing check and return their line numbers."""
        sent.append(steps)
        return list(range(len(steps)))

    seen = types.SimpleNamespace(inverted=False, frame_time=0.03, _step=record_steps)
    o = {"index": 2, "at": [5.0, 0.0, 1.0], "distance": 5.0, "body": 1.0, "shield": 0.0}
    shot = types.SimpleNamespace(enemy=o, away=5.0, want=0.0, pulls=True, may_have_rounds=True, unarmed=False, reach=False, keep=False)
    for quick, least, most in ((True, 0.22, 0.32), (False, 0.38, 0.49)):
        lv.fight = {"note": {}, "fired": {}, "quick": quick}
        del sent[:]
        for k in range(12):
            second = 50.0 + 0.1 * k
            lv.vital_at = second
            here = {"point": [0.0, 0.0, 1.0], "direction": [1.0, 0.0, 0.0], "second": second}
            lv.track_step(seen, pad, 950.0 + second, second, here, shot)
        pulled = pull_times(sent)
        apart = [round(q - p, 2) for p, q in zip(pulled, pulled[1:])]
        assert len(apart) >= 2 and all(least <= x <= most for x in apart), (quick, pulled, apart)
    o.update(shield=1.0)
    lv.others, lv.grenades, lv.threw_at = [dict(o, peace=False)], 2, None
    assert lv.may_throw(o, [o], {}, 60.0, False) and not lv.may_throw(o, [o], {}, 60.0, True)
    let_go = lv.untrack()
    assert [q[0] for q in let_go] == ["drop", "up", "stick"] and not lv.untrack(), let_go


def pull_times(sent):
    """Return the times the trigger goes down, in seconds from the first push.
    Each push cancels pending commands from the previous push. Ignore commands due at or after
    the next push, 0.1 seconds later. Another down command while the trigger is held adds no pull."""
    pulled, is_down = [], False
    for k, steps in enumerate(sent):
        assert steps[0] == ("drop", []), steps
        at = 0.0
        for q in steps:
            at += float(q[2]) if len(q) > 2 else 0.0
            if q[0] in ("down", "up") and at < 0.1:
                if q[0] == "down" and not is_down:
                    pulled.append(round(0.1 * k + at, 2))
                is_down = q[0] == "down"
    return pulled
