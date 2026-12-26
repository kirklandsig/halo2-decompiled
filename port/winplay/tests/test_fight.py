"""port/winplay/tests/test_fight.py: the level answer in a fight: strength read, the view kept on an enemy, the way back,
blows, grenades and rams."""

import math
import os
import re
import struct
import types

from winplay import geometry, level_report, memory, player_report
from winplay.player import aim, arms, common, fight, level, look, movers, retreat, sight, stands, view, vitals
from winplay.tests.support import change, check, put_back, scratch_folder
from winplay.tests.worlds import DeviceWorld
from winplay.tests.level_worlds import answer_of
from winplay.tests.fight_worlds import (
    ArmsWatcher, ArmsWorld, ClimbWorld, FightWatcher, FightWorld, RuleWatcher, RuleWorld, SquadWorld, UnitWatcher,
    fire_world_run)


@check
def level_vitality():
    """The level answer reads the body and shield of the player's unit and the units near it (the object headers: a unit of
    another team, one of its own), and keeps each hit with the nearest units of another team (distance, height, place) and each
    death (a set back after its reads) with the last read near the lowest body; the report says so in counts and places."""
    w, lv = fire_world_run(retreat=False)
    s = lv.summary()["vitality"]
    assert w.deaths >= 1 and len(s["deaths"]) == w.deaths and s["hits"], (w.deaths, s["deaths"], len(s["hits"]))
    # a death on the way to an enemy: a way of no volume
    lost = dict(s, deaths=[dict(s["deaths"][0], **{"way place": [None, 3]})])
    assert "way to an enemy place 3" in "\n".join(level_report.vitality_text(lost)), "a death on a way of no volume"
    lost["deaths"][0]["way aim"] = "a weapon"
    assert "way to a weapon place 3" in "\n".join(level_report.vitality_text(lost)), "a death on the way to a weapon"
    d = s["deaths"][0]
    near = d["read near the lowest body"]["nearest"]
    assert near and near[0][0] <= 3.7 and near[0][1] == 0 and abs(near[0][3][0] + 0.5) < 0.01 and \
        abs(near[0][3][1] - 7.2) < 0.01, d
    lowest = d["read near the lowest body"]
    assert lowest["others within"][1] == 1 and lowest["team within"][0] == 1, d
    assert lowest["body"] < 1.0 and d["hits in the last 30 s"] >= 1, d
    assert not s["retreats"]
    text = "\n".join(player_report.level_text(dict(lv.summary(), rows=lv.rows)))
    assert "death at" in text and "enemies within 5, 10, 20: 1, 1, 1" in text and \
        "(a biped, " in text and "the retreat off" in text, text
    return "%d death(s), the foe %.1f away at the last read" % (w.deaths, near[0][0])


@check
def level_retreat():
    """With the retreat, a unit whose shield falls under LEVEL_SHIELD_LOW goes back along its track, stands until its shield is
    full and walks on, and is not killed where a unit without it is. From a stand for a squad's end within an enemy's reach it
    steps back too."""
    w, lv = fire_world_run(retreat=True)
    s = lv.summary()
    went = s["vitality"]["retreats"]
    assert w.deaths == 0 and went and went[0]["back"] >= retreat.LEVEL_RETREAT_MIN and \
        went[0]["ended"] and went[0]["ended"].startswith("the shield is full"), (w.deaths, went)
    assert [p[0] for p in w.passed] == [9, 12], w.passed
    text = "\n".join(player_report.level_text(dict(s, rows=lv.rows)))
    assert "retreat at" in text and "0 deaths" in text, text

    class StoodWorld(SquadWorld):
        def read(self):
            self.reach = 3.6 if self.living_wait() else 0.0
            SquadWorld.read(self)

    def stood(**kw):
        return fire_world_run(watcher=FightWatcher, kind=StoodWorld, foe_until=1e9, foe=(3.0, 4.95, 1.0), limit=150.0,
                              shield=0.1, body=0.05, **kw)
    with put_back():
        change(LEVEL_RETREAT_MIN=2.5)     # (its track is 3.4 long in all)
        (stays, _), (back, lv) = stood(retreat=False), stood()
    steps = lv.summary()["vitality"]["retreats"]
    assert stays.deaths >= 1 and back.deaths == 0 and steps and steps[0]["answering"] is None and \
        steps[0]["ended"].startswith("the shield is full"), (stays.deaths, back.deaths, steps, [r["what"] for r in lv.rows][-10:])
    return "%d retreat(s), 0 deaths, volume 12 at %.0f s (the lowest body %.2f)" % (len(went), w.passed[-1][1], w.lowest)


@check
def level_retreat_way():
    """On a kept way that the retreat goes back along, the walk then goes forward again by the places it went back by: into
    the list that says how each leg is made too, where the way has one."""
    places = [[3.0, 2.0, 0.0], [2.0, 3.0, 0.0], [1.0, 4.0, 0.0], [0.0, 4.6, 0.0], [-1.0, 5.2, 0.0], [-2.0, 5.2, 0.0],
              [-3.0, 5.4, 0.0], [-4.5, 5.6, 0.0], [-6.0, 6.0, 0.0]]
    way = {"level": None, "start": None, "file": "stand-in", "holds": {}, "avoid": {}, "ways": {12: places}}
    for ways in (way, dict(way, jumps={12: places[-1:]})):
        w, lv = fire_world_run(retreat=True, ways=ways, body=0.1)
        s = lv.summary()
        walked = s["way file"]["walked"]
        assert lv.problem is None and w.deaths == 0 and [p[0] for p in w.passed] == [9, 12] and s["vitality"]["retreats"] and \
            any(n.get("again after a retreat") for n in walked), (lv.problem, w.deaths, w.passed, s["vitality"]["retreats"], walked)
    return "forward again on a plain way and on one with a jump"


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
    assert w.foe_gone is not None and w.deaths == 0 and w.told >= 0.7 * w.fired and max(lv.climbs.values()) >= 4.0, (
        w.foe_gone, w.deaths, w.told, w.fired, lv.climbs)
    assert w2.told < 0.5 * w2.fired and (w2.foe_gone is None or w2.foe_gone > w.foe_gone + 10.0), (
        w2.foe_gone, w2.told, w2.fired)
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
    fast = [q for q in lv.rows if "the fight, a turn" in q["what"] and re.search(r"\((\d+) degrees", q["what"]) and
            int(re.search(r"\((\d+) degrees", q["what"]).group(1)) >= common.LEVEL_TURN_FAST]
    assert fast and lv.turn_fast is not None and lv.turn_fast > 1.5 * lv.turn_rate, (len(fast), lv.turn_fast, lv.turn_rate)
    return "the enemy gone at %.0f s, %d of %d reads of fire told; without the rule %s, %d of %d" % (
        w.foe_gone, w.told, w.fired, "never" if w2.foe_gone is None else "at %.0f s" % w2.foe_gone, w2.told, w2.fired)


class SpunWorld(ClimbWorld):
    """ClimbWorld (its weapon lifting nothing) whose look stick, right over, turns the view 2.1 times as fast from its seventh
    read in a row on."""

    def __init__(self, *args, **world):
        ClimbWorld.__init__(self, *args, climb=0.0, **world)
        self.over = 0

    def look_part(self, v):
        return ClimbWorld.look_part(self, v) * (2.1 if abs(v) >= 0.99 and self.over > 5 else 1.0)

    def read(self):
        self.over = self.over + 1 if abs(self.sticks["right"][0]) >= 0.99 else 0
        ClimbWorld.read(self)


@check
def level_spin():
    """A turn with the look stick right over goes further than its length says, past 180 degrees for a long one. The turn's
    end the other way round is read as the long way, its later reads count more, and an enemy behind the unit is fired at
    after a turn or two; without the rule the unit swings past it again and again."""
    w, lv = fire_world_run(watcher=FightWatcher, kind=SpunWorld, foe_until=1e9, fight=True, foe=(-1.4, 0.3, 1.0),
                           turn=-10.0, shield=0.03, body=0.01, limit=120.0)
    turns = [q for q in lv.rows if "the fight, a turn" in q["what"]]
    assert w.foe_gone is not None and w.deaths == 0 and len(turns) <= 3 and lv.turn_fast is not None and \
        6.0 <= lv.turn_fast <= 14.0, (w.foe_gone, len(turns), lv.turn_fast)

    def swings(late, turned):
        """The turns at an enemy that stands 138 degrees off until it is within 40, by one player's turns."""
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
    """The aim on a machine so busy that the game's frames come a fifth of a second apart: a push of the look stick lasts three
    of them at the least, for the game holds the stick for a whole one, and the enemy is gone. With pushes as short as at a
    quick pace each turns the view too far, and nothing tells."""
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
    assert rule is not None and rule.near == 0.6 and rule.curve == w.CURVE, rule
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
    """The fight's aim by that rule: at an enemy that walks round the first shot that tells comes sooner and more of the fire
    tells than by the pushes one after another, and the enemy is gone sooner; the push after it lets the trigger and the
    stick go."""
    (a, la, gone), (b, lb, slower) = rule_run(), rule_run(rule=False)
    first, part = [since_begun(lv, w.first_told) for w, lv in ((a, la), (b, lb))], [w.told / max(1.0, w.fired) for w in (a, b)]
    assert la.problem is None and a.deaths == 0 and la.tracks[0] > 20 and not lb.tracks[0], (la.problem, a.deaths, la.tracks)
    assert gone < 0.7 * slower and part[0] > part[1] and first[0] <= first[1], (gone, slower, part, first, la.tracks)
    assert "right-trigger" not in a.downs and abs(a.sticks["right"][0]) < 0.01 and not la.tracked and \
        [p[0] for p in a.passed] == [9, 12], (a.downs, a.sticks, a.passed)
    text = "\n".join(player_report.level_text(dict(la.summary(), rows=la.rows)))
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
    """A weapon fired pull by pull is pulled on over the pushes that are made again ten times a second, at its own pace: one
    that gives a shot a pull sooner than one that fires a burst. No grenade is thrown while the view is kept so and there is
    something to fire, and letting go drops what waits."""
    w = RuleWorld([0.0, 0.0, 1.6], {}, (9,), record=False)          # (the view is the one given here)
    lv, sent = answer_of(w, RuleWatcher), []
    lv._row = lambda *args: None
    pad = types.SimpleNamespace(made_lines={})
    assert lv.look_rule(50.0) is not None, "the rule is not read"
    seen = types.SimpleNamespace(inverted=False, frame_time=0.03,
                                 _step=lambda pad, now, steps, note: sent.append(steps) or list(range(len(steps))))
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
    """When the trigger went down, by pushes made 0.1 s apart that each drop what still waits of the one before."""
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


@check
def level_struck():
    """Who struck the unit last, by the game's own record in the unit, read once more after its death through the handle it
    had, and told with the death; a record of nothing is told as nothing."""
    class Struck(UnitWatcher):
        gone, record = False, [(900, 0.4, 0x00090002, -1), (960, 2.5, 0x000a0003, -1), (-1, 0.0, -1, -1), (30, 0.1, 0x00050001, 0)]

        def value(self, spec):
            return -1 if self.gone and spec[0] == common.PLAYER_UNIT_HANDLE else UnitWatcher.value(self, spec)

        def read_at(self, address, size):
            if address == 0x20000 + vitals.UNIT_STRIKES:
                return b"".join(struct.pack("<ifii", *q) for q in self.record)
            if size == 4 and address & 0xffff == 0:
                return struct.pack("<I", 0xe1230000 + (address >> 16))
            if self.gone and address == 0x20000 + common.OBJECT_VITALITY:
                return struct.pack("<4f", 1.0, 1.0, 0.0, 0.0)
            return UnitWatcher.read_at(self, address, size)

    def ended(record=None):
        w, lv = fire_world_run(watcher=Struck, retreat=False, limit=40.0)
        if record is not None:
            lv.watcher.record = record
        lv.deaths = []
        lv.vital_at = None
        lv.read_vitals(50.0)
        lv.watcher.gone, lv.fresh_before = True, 60.0
        lv.read_vitals(52.0)
        lv.note_death(54.0, 1)
        lv.watcher.gone = False
        return lv, lv.deaths[-1]
    lv, d = ended()
    s = d["struck"]
    assert s["after"] and s["body"] == 0.0 and [(q["index"], q["ago"]) for q in s["by"]] == [(3, 0), (2, 60), (1, 930)] and \
        s["by"][0]["kind"] == 1 and s["by"][0]["amount"] == 2.5 and s["by"][2]["itself"] and s["by"][0]["definition"] == 4, s
    text = "\n".join(level_report.vitality_text(dict(lv.summary()["vitality"], deaths=[d])))
    assert "hurt last by a vehicle 3 (definition 0x4) 2.0 away of its own side 2.50 in all, " in text and "itself or its fall" in text \
        and "2.0 s before" in text, text
    lv, d = ended([(-1, 0.0, -1, -1)] * 4)
    assert d["struck"]["by"] == [] and "hurt last" not in "\n".join(level_report.vitality_text(dict(lv.summary()["vitality"], deaths=[d]))), d
    return "a vehicle's stroke of 2.5 read after the death, an enemy's 2 s before it, the unit's own; an empty record told as none"


@check
def level_rest_in_fire():
    """A place to rest that is in an enemy's fire. After a set back to one the unit walks on with the first hit: without the rule it stands there for its shield and is lost, again and again. And a retreat whose shield has not risen for
    LEVEL_RETREAT_FILL seconds goes further back or on, not after LEVEL_RETREAT_MOST."""
    go = lambda **kw: fire_world_run(foe_until=1e9, **kw)
    here = dict(foe=(-1.2, -1.0, 1.0), reach=2.6, shield=0.15, body=0.2, back_at=45.0, limit=200.0)
    w, lv = go(**here)
    quiet = level.LevelAnswer.read_vitals

    def unhit(self, second):
        got = quiet(self, second)
        if self.back_rest is not None:
            self.hit_at = None              # (as if a hit did not end the rest)
        return got
    with put_back():
        level.LevelAnswer.read_vitals = unhit
        w2, lv2 = go(**here)
    assert w.deaths == 0 and [p[0] for p in w.passed] == [9, 9, 12] and w2.deaths >= 2, (w.deaths, w.passed, w2.deaths,
                                                                                        w2.passed)
    rest = lv.summary()["vitality"]["stands after a set back"]
    assert rest and rest[0][1] - rest[0][0] <= 5.0, rest
    # a retreat everywhere in reach: the shield low, the body whole
    there = dict(foe=(1.0, 3.0, 1.0), reach=60.0, shield=0.05, body=0.0, limit=200.0)
    w3, lv3 = go(**there)
    with put_back():
        change(LEVEL_RETREAT_FILL=1e9)
        w4, lv4 = go(**there)
    told = [r["what"] for r in lv3.rows if "has not risen" in r["what"]]
    assert told and not [r for r in lv4.rows if "has not risen" in r["what"]], told
    assert [p[0] for p in w3.passed] == [p[0] for p in w4.passed] == [9, 12] and w3.passed[-1][1] < w4.passed[-1][1] - 15.0, (
        w3.passed, w4.passed)
    return "rested %.0f s after the set back, 0 lives lost (%d without the rule); a shield that did not rise: there at %.0f s, " \
        "not %.0f" % (rest[0][1] - rest[0][0], w2.deaths, w3.passed[-1][1], w4.passed[-1][1])


def fight_run(fight=True, **kw):
    """A walk past an enemy that is there for good unless it is shot: the world, the level answer, the fights' records."""
    w, lv = fire_world_run(watcher=FightWatcher, kind=FightWorld, foe_until=1e9, fight=fight, **kw)
    return w, lv, lv.summary()["vitality"]["fights"]


@check
def level_fight():
    """The fight: with an enemy near, or in range once the unit was hit, the view is turned at it and the trigger held in
    bursts until it is gone, and the walk goes on, without a death where the answer that only walks has them; the report says
    each."""
    w, lv, fights = fight_run()
    bursts = sum(f["bursts"] for f in fights)
    assert w.foe_gone is not None and w.deaths == 0 and [p[0] for p in w.passed] == [9, 12], (
        w.foe_gone, w.deaths, w.passed, fights)
    assert fights and sum(f["gone"] for f in fights) == 1 and bursts >= 3 and all(f["ended"] for f in fights) and \
        w.told >= 0.8 * w.fired, (fights, w.told, w.fired)
    text = "\n".join(player_report.level_text(dict(lv.summary(), rows=lv.rows)))
    assert "1 enemies gone" in text and "fight at" in text and "a burst at" in text, text
    w2, _, fights2 = fight_run(fight=False, retreat=False)
    assert w2.deaths >= 1 and w2.fired == 0 and not fights2, (w2.deaths, w2.fired)
    return "the enemy gone at %.0f s after %d bursts (%d of %d reads told), 0 deaths (without the fight %d)" % (
        w.foe_gone, bursts, w.told, w.fired, w2.deaths)


@check
def level_fight_not():
    """No fight with a unit whose team is at peace with the player's by the level's table, whatever its team. An enemy that no
    burst tells on (a wall between) is let be, and the walk goes on. Nothing is fired past a unit at peace that stands in the
    line."""
    w, lv, fights = fight_run(peace=6, shield=0.0)
    assert w.fired == 0 and not fights and [p[0] for p in w.passed] == [9, 12] and \
        not any(any(r[5]) for r in lv.vital_rows), (w.fired, fights, w.passed)
    w, _, walled = fight_run(wall=True, shield=0.0)
    assert w.fired and sum(f["let be"] for f in walled) >= 1 and [p[0] for p in w.passed] == [9, 12], (walled, w.passed)
    w, _, behind = fight_run(ally=True, shield=0.0)
    held = sum(f.get("ally in the line", 0) for f in behind)
    assert w.fired == 0 and held and [p[0] for p in w.passed] == [9, 12], (w.fired, behind, w.passed)
    return "a walled one let be after %d bursts; %d held for an ally" % (sum(f["bursts"] for f in walled), held)


def beside_enemy(away, shield=0.0):
    """A quiet_answer() with one enemy AWAY to the east and volume 27 in its list of hops."""
    lv = quiet_answer()
    lv.last_second, lv.hops = 10.0, [{"index": 27}]
    lv.vital = {"second": 10.0, "body": 1.0, "shield": 1.0, "max shield": 1.0, "place": None}
    lv.others = [{"distance": away, "kind": 0, "same team": False, "index": 4, "team": 0, "peace": False,
                  "height": 0.0, "at": [away, 0.0, 1.0], "body": 1.0, "shield": shield}]
    return lv


@check
def level_fight_begins():
    """There is no fight before a wait is gone for: units stand at touching distance in a level's opening scene, its teams not
    yet set. One whose body is held just above none is no enemy to fight. One further off than a fight begins for is not let
    go while the shots tell, and is a while after they did."""
    lv = beside_enemy(0.5)
    step = lambda: lv.fight_step(VIEW, None, 10.0, 10.0, at_east(0.0))
    lv.hops = []
    assert not step() and not lv.fights, lv.fights
    lv.hops, lv.others[0]["body"] = [{"index": 27}], 0.001
    assert not lv.enemies() and not step() and not lv.fights, lv.fights
    lv.others[0]["body"] = 1.0
    assert step() and len(lv.fights) == 1, lv.fights
    lv.others[0].update({"distance": 5.0, "at": [5.0, 0.0, 1.0]})
    lv.hit_at, lv.fight["told at"] = None, 9.0
    assert step() and lv.fight is not None
    lv.fight["told at"] = 5.0
    assert not step() and lv.fight is None


@check
def level_fight_trigger():
    """The trigger is held from push to push, whatever a frame takes: a push only asks for it, for so many ticks."""
    for frame in (0.0, 0.8, 0.03):
        lv, pushes = beside_enemy(2.5), []
        lv._push = lambda *args, **kw: pushes.append((args[6], kw.get("hold")))
        here = dict(at_east(0.0), direction=[0.9724, 0.0, -0.2334])
        assert lv.fight_step(types.SimpleNamespace(inverted=False, frame_time=frame), None, 10.0, 10.0, here)
        steps, hold = pushes[-1]
        assert hold and steps[-1][2].endswith("t"), (frame, pushes)


@check
def level_fight_or_back():
    """With its shield low the unit leaves the fight for a retreat only where there is somewhere to go back to: by the track,
    or, with the track begun anew at a jump, by the way it came."""
    way = {"places": [[x, 0.0, 1.0] for x in (-9.0, -6.0, -3.0, -1.0, 2.0)], "at": 4, "runs": [False] * 5, "volume": 27}
    for kept in (None, way):
        lv = beside_enemy(3.5, shield=1.0)
        lv.state, lv.target, lv.kept, lv.vital["shield"] = "walk", (40, 27), kept, 0.2
        lv.track = [{"at": [0.0, 0.0, 1.0], "full": False, "second": 9.0}]
        fought = [lv.fight_step(VIEW, None, 10.0, 10.0, at_east(0.0)) for _ in (1, 2)]
        assert (lv.fight is not None and all(fought)) == (kept is None), (kept, fought, lv.fights[-1])
        assert (lv.back_path([0.0, 0.0, 1.0], 0, None) is None) == (kept is None), kept
    assert lv.way_back([0.0, 0.0, 1.0]) == ([[-1.0, 0.0, 1.0], [-3.0, 0.0, 1.0], [-6.0, 0.0, 1.0], [-9.0, 0.0, 1.0]], 9.0)
    assert lv.way_back([-5.5, 0.0, 1.0])[0] == [[-6.0, 0.0, 1.0], [-9.0, 0.0, 1.0]]     # (not forward again from further back)


@check
def steps_in_ticks():
    """While frames come faster than two ticks each, a push's reads are given as two of the game's ticks a read; else as they
    are."""
    class Pad:
        def play(self, now, steps):
            self.got = [step[1:3] + step[4:] for step in steps]
            return [step[0] for step in steps]

    a = view.ViewAnswer(0.0, 1.0, (0, 1))
    steps, got = [("press", ["x-button", "4r"]), ("stick", ["left", "0", "0"], "+12r"), ("press", ["y-button", "3t"], "+20t"),
                  ("press", ["b-button", "0.5"], "+0.2")], {}
    for a.frame_time in (0.0, 0.2, 0.025):
        pad = Pad()
        a._step(pad, 0.0, steps, "a push")
        got[a.frame_time] = pad.got
    as_given = [("press", ["x-button", "4r"]), ("stick", ["left", "0", "0"], "+12r"), ("press", ["y-button", "3t"], "+20t"),
                ("press", ["b-button", "0.5"], "+0.2")]
    assert got[0.0] == got[0.2] == as_given, got
    assert got[0.025] == [("press", ["x-button", "8t"]), ("stick", ["left", "0", "0"], "+24t"), as_given[2],
                          as_given[3]], got[0.025]
    return "4 reads are 8 ticks at 40 frames a second and stay reads at 5; ticks and seconds are left as they are"


def in_hands(**kw):
    """A walk with the weapons and rounds given."""
    return fire_world_run(watcher=ArmsWatcher, kind=ArmsWorld, foe_until=1e9, fight=True, **kw)


def loads_of(lv):
    """The level answer's rows on a load of the weapon in hand."""
    return [r for r in lv.rows if "the weapon in hand loaded" in r["what"]]


@check
def level_load():
    """A weapon with nothing loaded and rounds to spare is taken in hand between fights and loaded, and a load that does not
    come is given up. On a way that is run, only at a rest or with no round loaded in either weapon. The live table has
    each row with the rounds held."""
    far = (30.0, 30.0, 1.0)
    w, lv = in_hands(rounds=((20, 40), (0, 108)), fills=36, foe=far)
    a = lv.summary()["vitality"]["arms"]
    assert w.held_weapons[1][1] == [36, 72] and w.held_weapons[0][1] == [20, 40] and w.filled == 1 and \
        a["loaded"] == 1 and a["swaps"] == 1 and [p[0] for p in w.passed] == [9, 12], (w.held_weapons, a, w.passed)
    text = "\n".join(player_report.level_text(dict(lv.summary(), rows=lv.rows)))
    assert "loaded between fights: 1 times" in text and "to load it (0 rounds loaded, 108 to spare)" in text, text
    with scratch_folder() as d:
        live = os.path.join(d, "level-live.tsv")
        write = lv.live_row(live)
        write({"run second": 5.0, "what": "a row"})
        write({"run second": 6.5, "what": "another"})
        with open(live) as f:
            rows = [line.rstrip("\n").split("\t") for line in f]
    assert [(q[0], q[3]) for q in rows] == [("5.0", "a row"), ("6.5", "another")] and "*36+72" in rows[0][2], rows
    # (one that no tap loads: its tries, then the walk)
    w2, lv2 = in_hands(rounds=((20, 40), (0, 108)), fills=0, foe=far)
    tries = len(loads_of(lv2))
    assert [p[0] for p in w2.passed] == [9, 12] and arms.LOADS <= tries <= 4 * arms.LOADS, (w2.passed, tries)
    line = {"level": None, "start": (0.0, 0.0, 1.0, 0.0), "file": "stand-in", "holds": {}, "avoid": {}, "runs": {9, 12},
            "ways": {9: [[1.5, 1.0, 0.0], [3.0, 2.0, 0.0]], 12: [[1.0, 3.0, 0.0], [-2.0, 4.0, 0.0], [-6.0, 6.0, 0.0]]}}
    early = []
    for loaded in (0, 20):
        w3, lv3 = in_hands(rounds=((loaded, 40), (0, 108)), fills=36, foe=far, ways=line)
        early.append(min(r["run second"] for r in loads_of(lv3)) < w3.passed[0][1])
    assert early == [True, False], early
    return "a weapon loaded at the first try, one that does not load left after %d" % tries


@check
def level_few_rounds():
    """A weapon of few rounds is fired pull by pull at an enemy in reach, and no trigger stays held once the fight is over."""
    w, lv = in_hands(rounds=((36, 72), (0, 0)), fills=36, shield=0.05, body=0.02, hit=0.25)
    pulled = [r["what"] for r in lv.rows if "(a pull)" in r["what"]]
    assert w.foe_gone is not None and pulled and not w.downs and not lv.trigger_may_be_on, (w.foe_gone, pulled, w.downs)
    told = lv.summary()["vitality"]["arms"]["told"]
    assert told and told[0][0] == 10 and sum(t[3] for t in told) > 0 and sum(t[4] for t in told) > 0.5, told
    return "%d pulls" % len(pulled)


@check
def level_cover():
    """A retreat from inside a way file's cover box goes by its places to the last, out of the enemy's reach, and in a stand
    the unit comes out again by them."""
    class CoverWorld(SquadWorld):
        """The unit is in the enemy's reach where its stand begins."""

        def read(self):
            self.reach = 3.6 if self.living_wait() else 0.0
            SquadWorld.read(self)

    def go(covers):
        way = {"level": None, "start": (0.0, 0.0, 1.0, 0.0), "file": "stand-in", "holds": {}, "avoid": {}, "ways": {},
               "covers": covers}
        w, lv = fire_world_run(watcher=FightWatcher, kind=CoverWorld, foe_until=1e9, foe=(3.0, 4.95, 1.0), limit=150.0,
                               shield=0.1, body=0.05, ways=way)
        return w, lv, lv.summary()["vitality"]["retreats"]
    w, lv, retreats = go([{"volume": 9, "box": [1.0, 5.0, 0.5, 4.0], "places": [[3.0, 1.0, 0.0], [3.0, -1.5, 0.0]]}])
    assert w.deaths == 0 and retreats and retreats[0]["cover"] == 9 and \
        retreats[0]["ended"].startswith("the shield is full") and abs(retreats[0]["stood at"][1] + 1.5) <= 0.6, (
            w.deaths, retreats)
    said = [r["what"] for r in lv.rows]
    assert any("out from the place out of sight, place 1 of 1" in line for line in said), said[-8:]
    text = "\n".join(player_report.level_text(dict(lv.summary(), rows=lv.rows)))
    assert "to a place out of sight" in text, text
    w2, _, retreats2 = go([])
    assert not any(r.get("cover") for r in retreats2), retreats2
    return "%d deaths, back along the track %d" % (w.deaths, w2.deaths)


VIEW = types.SimpleNamespace(inverted=False, frame_time=0.05)


def at_east(x, y=0.0):
    """The unit's read at (X, Y), looking east."""
    return {"unit centre": [x, y, 1.0], "point": [0.0, 0.0, 1.6], "direction": [1.0, 0.0, 0.0], "second": 10.0}


def quiet_answer():
    """A level answer of no run: it says nothing and pushes nothing."""
    w = FightWorld([0.0, 0.0, 1.6], {9: ((3.0, 2.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff)}, (9,))
    lv = answer_of(w, FightWatcher)
    lv._row, lv._push = lambda *args: None, lambda *args, **kw: None
    return lv


def track_east(count, start=0.0):
    """COUNT places one unit apart on the way east from START, the first with the shield full."""
    return [{"at": [x + start, 0.0, 1.0], "full": x == 0, "second": 1.0} for x in range(count)]


def stood(shield, seconds, body=1.0, away=4.5, full=0.2, magazine=None, sees=None, back=False, came=True):
    """A fight of SECONDS with an enemy of SHIELD, AWAY from the unit, whose own shield is at FULL and its body at BODY: the
    pushes, how each fight ended, the level answer. MAGAZINE: the rounds of its one weapon; SEES: whether the enemy is seen;
    BACK: a retreat may begin; CAME: there is a track to go back along."""
    lv, pushes = quiet_answer(), []
    lv._push = lambda *args, **kw: pushes.append(args[7])
    lv.hops, lv.stand_for, lv.strikers, lv.grenades = [{"index": 27}], [40, 0.0], {4}, 0
    lv.track = track_east(10, -9.0) if came else []
    lv.others = [{"distance": away, "kind": 0, "same team": False, "index": 4, "team": 0, "peace": False,
                  "height": 0.0, "at": [away, 0.0, 1.0], "body": 0.6, "shield": shield}]
    if magazine is not None:
        lv.arms = {"slot": 0, "held": [{"index": 9, "slot": 0, "loaded": magazine, "spare": 0}]}
        lv.with_rounds, lv.most_loaded = {9}, {9: magazine}
    for t in range(10, 10 + seconds):
        now = float(t)
        lv.last_second = lv.hit_at = now
        lv.vital = {"second": now, "body": body, "shield": full, "max shield": 1.0, "place": None}
        if sees is not None:
            lv.sight[4] = {"sees": sees, "at": now, "seen": now if sees else -1e9}
        lv.others[0]["body"] -= 0.03  # (each burst tells: one that does not is let be)
        if not lv.fight_step(VIEW, None, now, now, at_east(0.0)) and back:
            lv.retreat_step(VIEW, None, now, now, at_east(0.0))
    return pushes, [f["ended"] for f in lv.fights], lv


@check
def level_finish():
    """An enemy whose shield is down is finished before the step back, for FINISH_MOST seconds, but not by a unit whose
    body is low. With no place to go back to the fight goes on. One 10 away is not fired at, seen or not, and no grenade is
    thrown with none held."""
    for_retreat = lambda ended: [bool(e) and "the retreat's turn" in e for e in ended]
    down, ended, lv = stood(0.0, 4)
    assert len(down) >= 3 and ended == [None] and lv.finishes == 1, (down, ended)
    up, ended, _ = stood(0.8, 4)
    assert not up and ended and all(for_retreat(ended)), (up, ended)
    held, ended, _ = stood(0.8, 14, back=True, came=False)
    assert len(held) >= 8 and len(ended) <= 3 and not any(for_retreat(ended)), (held, ended)
    long, ended, _ = stood(0.0, 12)
    assert any(for_retreat(ended)) and len(long) < 12, (long, ended)
    weak, ended, _ = stood(0.0, 4, body=0.3)
    assert not weak and all(for_retreat(ended)), (weak, ended)
    near, far, hidden = [stood(0.0, 4, away=away, full=1.0, magazine=36, sees=sees)[0]
                         for away, sees in ((6.0, True), (10.0, True), (10.0, False))]
    assert len(near) >= 3 and all("a pull" in p for p in near) and not far and not hidden, (near, far, hidden)
    assert not any("grenade" in p for p in down + long)
    return "finished for %d pushes with the shield low" % len(long)


@check
def level_retreat_track():
    """A retreat leaves out the loops that the retreats before it made. With rounds left it goes before a weapon on the floor,
    and none begins while one has just failed."""
    lv = quiet_answer()
    xs = [0.0, 1.0, 2.0, 3.0, 4.0, 5.0, 6.0, 5.1, 4.1, 3.1, 4.0, 5.0, 6.1, 7.0, 8.0]
    lv.track = [{"at": [x, 0.0, 1.0], "full": x == 0.0, "second": 1.0} for x in xs]
    lv.vital = {"body": 1.0, "shield": 0.2}
    assert lv.begin_retreat(2.0, at_east(8.0), len(xs) - 1) and \
        [q[0] for q in lv.retreat["places"]] == [8.0, 7.0, 6.0, 5.0, 4.0, 3.0, 2.0, 1.0, 0.0], lv.retreat["places"]
    lv.track[3]["at"][2] = 4.0  # (one under the other are two)
    assert [lv.track[k]["at"][0] for k in lv.track_back(9)] == [3.1, 4.0, 3.0, 2.0, 1.0, 0.0]

    weapon = {"index": 9, "slot": 0, "loaded": 0, "spare": 40}
    lv.arms, lv.retreat_on = {"slot": 0, "held": [weapon]}, True
    lv.vital["max shield"] = 1.0
    turns = [lv.going_back(2.0)]
    lv.retreat_quiet = 5.0
    turns.append(lv.going_back(2.0))
    lv.retreat_quiet, weapon["spare"] = None, 0
    turns.append(lv.going_back(2.0))
    assert turns == [True, False, False], turns


def way_east(first, last, **more):
    """A way to volume 12 that is on its way from FIRST to LAST along y = 0."""
    count = last - first + 1
    return dict({"places": [[float(x), 0.0, 1.0] for x in range(first, last + 1)], "runs": [False] * count, "volume": 12,
                 "fails": 0, "backs": 0, "note": {"reached": 0}}, **more)


@check
def level_way_after_retreat():
    """A unit pushed off its way joins it again where it is nearest, and does not walk back to where it was left; one pushed
    further off than that has its way ended, when there is a planner to plan one from there."""
    lv = quiet_answer()
    lv.track, lv.vital = track_east(9), {"body": 1.0, "shield": 0.2}
    for flung, joined in ((0.0, (11, 5)), (20.0, (9, 2))):
        assert lv.begin_retreat(2.0, at_east(8.0), 8), flung
        lv.retreat["walked"] = [[8.0, flung, 1.0], [7.0, flung, 1.0], [6.0, flung, 1.0]]
        kept = lv.kept = way_east(4, 12, at=5)
        lv.end_retreat("the shield is full again (1.00)", 3.0, at_east(6.2, 1.0))
        assert (len(kept["places"]), kept["at"]) == joined, (flung, kept)
    lv.kept, lv.planner, lv.retreat = way_east(4, 12, at=5), object(), None
    assert lv.follow_way(VIEW, None, 4.0, 4.0, at_east(6.2, 14.0)) is False and lv.kept is None


@check
def level_run_gives_way():
    """A run that has not begun gives way to the retreat once, with the shield low; one that has begun does not."""
    for shield, may, begun, gave in ((0.2, True, False, True), (0.8, True, False, False), (0.2, False, False, False),
                                     (0.2, True, True, False)):
        lv = quiet_answer()
        lv.ways, lv.track = None, track_east(9)
        lv.vital = {"body": 1.0, "shield": shield, "max shield": 1.0, "second": 10.0, "place": None}
        lv.others = [{"distance": 5.0, "kind": 0, "same team": False, "index": 4, "team": 0, "peace": False, "height": 0.0,
                      "at": [13.0, 0.0, 1.0], "body": 1.0, "shield": 1.0}]
        lv.kept = way_east(8, 12, at=1, runs=[True] * 5, note={"reached": 0, "places": 5, "pushes": 0})
        if not may:
            lv.kept["gives way"] = False
        if begun:
            lv.kept["run begun"] = True
        assert lv.follow_way(VIEW, None, 10.0, 10.0, at_east(8.0))
        got = (lv.retreat is not None, bool(lv.kept.get("run begun")), "gave way" in lv.kept["note"])
        assert got == (gave, not gave, gave), (shield, may, begun, got)


class StrikeWorld(FightWorld):
    """FightWorld whose unit of another team walks PACE a second at the player's unit from 9 away and, at touching distance,
    kills it with one stroke, whatever its shield."""

    def __init__(self, start, boxes, waits, pace=0.25, **world):
        FightWorld.__init__(self, start, boxes, waits, shield=0.0, body=0.0, **world)
        self.pace, self.home, self.near = pace, list(self.foe), 9.0

    def read(self):
        FightWorld.read(self)
        u, away = self.unit(), max(geometry.flat(self.unit(), self.foe), 0.01)
        if self.t < self.scene_end or self.t >= self.foe_until or away > 9.0:
            return
        self.near = min(self.near, away)
        if away <= 0.6:
            self.deaths += 1
            self.back_at, self.foe, self.foe_vital = self.t, list(self.home), [1.0, 1.0]
            return
        step = min(self.pace * DeviceWorld.FRAME, away - 0.5)
        self.foe = [self.foe[0] + (u[0] - self.foe[0]) / away * step, self.foe[1] + (u[1] - self.foe[1]) / away * step,
                    self.foe[2]]


@check
def level_backing():
    """An enemy with a shield, which kills with one stroke at touching distance and walks at the unit, is fired at from
    LEVEL_FIGHT_RANGE away on, the unit walking away from it once it is within KEEP_OFF. It is gone and the unit
    never touched; with neither distance kept the unit is killed. One that no burst reaches begins one such fight, not
    one after the other. FIGHT_FAR lies within the range that enemies are looked for in."""
    assert common.LEVEL_FIGHT_NEAR < fight.FIGHT_FAR <= common.LEVEL_FIGHT_RANGE, fight.FIGHT_FAR
    go = lambda: fire_world_run(watcher=FightWatcher, kind=StrikeWorld, foe_until=1e9, fight=True, foe=(1.5, 8.5, 1.0),
                                limit=200.0, hit=0.015)
    w, lv = go()
    s = lv.summary()["vitality"]
    assert w.deaths == 0 and w.foe_gone is not None and [p[0] for p in w.passed] == [9, 12] and \
        sum(f.get("backed", 0) for f in s["fights"]) >= 1 and s["fights"][0]["nearest"] > common.LEVEL_FIGHT_NEAR and \
        any("backing away" in r["what"] for r in lv.rows), (w.deaths, w.foe_gone, w.passed, w.near, s["fights"])
    with put_back():
        change(FIGHT_FAR=common.LEVEL_FIGHT_NEAR, KEEP_OFF=0.0)
        w2, lv2 = go()
    assert w2.deaths >= 1, (w2.deaths, w2.near)

    class WalledWorld(SquadWorld):
        """An enemy with a shield behind a wall, 5.5 from the unit."""

        def read(self):
            SquadWorld.read(self)
            u = self.unit()
            self.foe = [u[0], u[1] + 5.5, u[2]]
    w3, lv3 = fire_world_run(watcher=FightWatcher, kind=WalledWorld, foe_until=1e9, fight=True, limit=260.0, shield=0.0, wall=True)
    s3 = lv3.summary()["vitality"]
    assert len(s3["fights"]) == 1 and s3["fights"][0]["let be"] == 1 and s3["hunts"] and s3["hunts"][0]["pushes"] >= 1, (
        s3["fights"], s3["hunts"])
    return "gone at %.0f s, never nearer than %.1f; without the rule %d death%s; one behind a wall: %d bursts, then walked to" % (
        w.foe_gone, w.near, w2.deaths, "" if w2.deaths == 1 else "s", s3["fights"][0]["bursts"])


@check
def level_throw():
    """A grenade at an enemy with a shield 2.8 to 6.5 away that the view is on, at most three in a fight and 5 s apart, none
    with a unit at peace within 3.0 of it, and none at a lone enemy whose shield is gone; the fight is over sooner by them.
    """
    class ThrowWorld(FightWorld):
        """A grenade takes the shield, or 0.6 of the body, 2 s after its press."""

        def __init__(self, *a, **k):
            FightWorld.__init__(self, *a, **k)
            self.throws, self.bangs = [], []

        def play(self, now, steps):
            if any(st[1] == "press" and st[2][0] == "left-trigger" for st in steps):
                self.throws.append((round(self.t, 1), round(geometry.flat(self.unit(), self.foe), 2), self.foe_vital[1]))
                self.bangs.append(self.t + 2.0)
            return FightWorld.play(self, now, steps)

        def read(self):
            FightWorld.read(self)
            while self.bangs and self.t >= self.bangs[0]:
                self.bangs.pop(0)
                if self.foe_vital[1] > 0.0:
                    self.foe_vital[1] = 0.0
                else:
                    self.foe_vital[0] = max(0.0, self.foe_vital[0] - 0.6)
                    if self.foe_vital[0] <= 0.0:
                        self.foe_until = self.foe_gone = min(self.t, self.foe_gone or self.t)
    go = lambda **kw: fire_world_run(watcher=FightWatcher, kind=ThrowWorld, foe_until=1e9, fight=True, limit=300.0,
                                     **dict(dict(foe=(1.5, 7.5, 1.0), hit=0.01), **kw))
    w, lv = go()
    fights = lv.summary()["vitality"]["fights"]
    assert w.throws and all(aim.THROW_NEAR <= d <= common.LEVEL_THROW_FAR and sh >= common.LEVEL_FIGHT_SHIELD
                            for _, d, sh in w.throws) and all(f.get("throws", 0) <= aim.THROWS for f in fights) and \
        all(b[0] - a[0] >= aim.THROW_EVERY - 0.3 for a, b in zip(w.throws, w.throws[1:])) and \
        w.foe_gone is not None, (w.throws, fights, w.foe_gone)
    text = "\n".join(player_report.level_text(dict(lv.summary(), rows=lv.rows)))
    assert "%d throws" % fights[0]["throws"] in text, text
    with put_back():
        change(THROWS=0)
        w2, _ = go()
    assert not w2.throws and (w2.foe_gone is None or w2.foe_gone > w.foe_gone), (w2.throws, w2.foe_gone, w.foe_gone)
    w3, _ = go(foe_shield=0.0)
    assert not w3.throws, w3.throws
    with put_back():
        change(THROW_ALLY=50.0)
        w4, _ = go()
    assert not w4.throws, w4.throws
    return "%d thrown, the first %.1f away; the enemy gone at %.0f s, without them %s" % (
        len(w.throws), w.throws[0][1], w.foe_gone, "never" if w2.foe_gone is None else "at %.0f s" % w2.foe_gone)


class RamWorld(FightWorld):
    """FightWorld with a vehicle that repeatedly drives at the player's unit from different directions. Each pass aims
    at where the unit stood when the pass began and continues beyond it. The vehicle can hurt the unit once per pass
    but cannot kill it."""

    def __init__(self, start, boxes, waits, ram_from=24.0, every=17.0, speed=6.0, **world):
        FightWorld.__init__(self, start, boxes, waits, **world)
        self.ram_from, self.every, self.speed = ram_from, every, speed
        self.ram, self.ram_v, self.runs, self.rams, self.struck = [40.0, 40.0, 1.0], (0.0, 0.0), 0, 0, False

    def read(self):
        FightWorld.read(self)
        dt = DeviceWorld.FRAME
        if self.t < self.ram_from:
            return
        n = int((self.t - self.ram_from) / self.every) + 1
        u = self.unit()
        if n != self.runs:
            self.runs, self.struck = n, False
            a = self.math.radians(77.0 * n)
            c, s = self.math.cos(a), self.math.sin(a)
            self.ram, self.ram_v = [u[0] - 26.0 * c, u[1] - 26.0 * s, u[2]], (self.speed * c, self.speed * s)
        if self.t - self.ram_from - (n - 1) * self.every >= 40.0 / self.speed:
            self.ram_v = (0.0, 0.0)
        self.ram = [self.ram[0] + self.ram_v[0] * dt, self.ram[1] + self.ram_v[1] * dt, self.ram[2]]
        if not self.struck and self.ram_v != (0.0, 0.0) and geometry.flat(self.ram, u) <= 1.0:
            self.struck, self.rams = True, self.rams + 1
            self.body = max(0.05, self.body - 0.45)


class RamWatcher(FightWatcher):
    """FightWatcher with a RamWorld's vehicle (index 4, a kind 1 object of the other team); RIDES: the unit of the other team
    is held by it."""

    rides = False

    def objects(self, types=memory.OBJECT_UNIT_TYPES, most=memory.OBJECT_MOST):
        return FightWatcher.objects(self, types, most) + [(4, 1, 0x50000)]

    def read_at(self, address, size):
        w, idx, at = self.world, address // 0x10000 - 1, address & 0xffff
        if at == common.OBJECT_PARENT:
            return struct.pack("<i", 0x00070004 if idx == 2 and self.rides else -1)
        if idx != 4:
            return FightWatcher.read_at(self, address, size)
        if at == memory.UNIT_CENTRE:
            return struct.pack("<3f", *w.ram)
        if at == common.OBJECT_VITALITY:
            return struct.pack("<4f", 1.0, 0.0, 1.0, 0.0)
        if at == common.OBJECT_TEAM:
            return struct.pack("<h", 2)
        return None


@check
def level_aside():
    """A vehicle that comes at the unit is seen from its places (its way and speed) and stepped aside from, by a push across
    its way; the unit is struck less often than without, passes both volumes, and the report counts the steps. A slow
    vehicle, and one that will pass wide, are let go by."""
    go = lambda **kw: fire_world_run(watcher=RamWatcher, kind=RamWorld, foe_until=0.0, limit=240.0, walk=0.15, **kw)
    w, lv = go()
    with put_back():
        change(MOVER_FAST=1e9)
        w2, lv2 = go()
    s = lv.summary()["vitality"]
    assert s["dodged"] >= 3 and w.rams * 2 <= w2.rams and w2.rams >= 4 and not lv2.dodged, (
        s["dodged"], w.rams, w2.rams, s["dodges"][:6])
    assert [p[0] for p in w.passed] == [9, 12], w.passed
    d = s["dodges"][0]
    assert abs(d["speed"] - 6.0) < 1.0 and d["seconds"] <= movers.MOVER_SOON and abs(d["aside"]) < movers.MOVER_WIDE and \
        d["after"], d
    text = "\n".join(player_report.level_text(dict(lv.summary(), rows=lv.rows)))
    assert "stepped aside from a vehicle that came: %d times" % s["dodged"] in text and "aside, " in text, text
    slow, lvs = go(speed=2.0)
    assert not lvs.dodged, lvs.dodges
    # the way across, by hand: a vehicle 8 away along x at 6 a second passes 0.5 to the unit's right in 1.3 s
    lv.movers = {4: {"second": 10.0, "at": [0.0, 0.0, 0.0], "v": [6.0, 0.0], "speed": 6.0, "away": 8.0, "peace": False}}
    when, aside, _ = lv.coming([8.0, 0.5, 0.0], 10.0)
    assert abs(when - 8.0 / 6.0) < 1e-6 and abs(aside - 0.5) < 1e-6, (when, aside)
    assert lv.coming([8.0, -2.5, 0.0], 10.0) is None and lv.coming([-3.0, 0.0, 0.0], 10.0) is None and \
        lv.coming([8.0, 0.5, 5.0], 10.0) is None and lv.coming([8.0, 0.5, 0.0], 12.0) is None
    # on a run way with a vehicle near: short pushes with the stick kept over, a step aside between any two of them
    way = {"level": None, "start": None, "file": "stand-in", "holds": {}, "avoid": {}, "runs": {12}, "ways": {
        12: [[2.4, 2.6, 0.0], [1.0, 4.0, 0.0], [-1.0, 5.2, 0.0], [-3.0, 5.4, 0.0], [-4.5, 5.6, 0.0], [-6.0, 6.0, 0.0],
             [-7.5, 6.6, 0.0], [-9.0, 7.6, 0.0], [-10.4, 8.8, 0.0], [-11.6, 10.2, 0.0], [-12.6, 11.8, 0.0]]}}
    boxes = {9: ((3.0, 2.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff), 12: ((-12.6, 11.8, 0.8), 30.0, (1.2, 0.8, 2.0), 0xffff)}
    w3, lv3 = go(ways=way, boxes=boxes, every=8.0)
    n3 = lv3.summary()["way file"]["walked"][0]
    pushes = [int(re.search(r"\((\d+) reads", q["what"]).group(1)) for q in lv3.rows if "places" in q["what"] and
              "in one push" in q["what"]]
    assert n3.get("dashed", 0) >= 2 and [p[0] for p in w3.passed] == [9, 12] and min(pushes) <= common.WARY_READS, (
        n3, w3.passed, pushes)
    # On a dash way: the unit's own speed counts. One that follows the unit no faster than it goes itself never
    # comes, one 1.4 to the side goes by, one the unit runs toward comes sooner than at a unit that stands
    lv.movers = {4: {"second": 10.0, "at": [0.0, 0.0, 0.0], "v": [6.0, 0.0], "speed": 6.0, "away": 4.0, "peace": False}}
    dash = lambda u, own: lv.coming(u, 10.0, movers.DASH_WIDE, movers.DASH_SOON, own)
    assert dash([4.0, 0.5, 0.0], (6.0, 0.0)) is None and dash([4.0, 1.4, 0.0], (0.0, 0.0)) is None and \
        abs(dash([4.0, 0.5, 0.0], (2.0, 0.0))[0] - 1.0) < 1e-6 and abs(dash([4.0, 0.5, 0.0], (-2.0, 0.0))[0] - 0.5) < 1e-6
    w4, lv4 = go(ways=dict(way, dashes={12}), boxes=boxes, every=8.0)
    first = lambda q, name: next(p[1] for p in q.passed if p[0] == name)
    assert [p[0] for p in w4.passed] == [9, 12] and lv4.dodged <= lv3.dodged and w4.rams <= w3.rams + 1, (
        w4.passed, lv4.dodged, lv3.dodged, w4.rams, w3.rams)
    return "%d passes, struck %d times, %d steps aside; without: %d passes, struck %d times; on a run way %d of %d pushes " \
        "with the stick kept over, %d steps aside, struck %d times, there at %.0f s; on a dash way %d, %d, %.0f s" % (
            w.runs, w.rams, s["dodged"], w2.runs, w2.rams, n3["dashed"], n3["pushes"], lv3.dodged, w3.rams,
            first(w3, 12), lv4.dodged, w4.rams, first(w4, 12))


@check
def level_no_round():
    """A unit on its way to a volume with no round left goes on past the enemies, several places a push, and strikes at none;
    and a rider further away than RIDER_NEAR is not fired at."""
    way = {"level": None, "start": None, "file": "stand-in", "holds": {}, "avoid": {}, "ways": {
        12: [[2.4, 2.6, 0.0], [1.8, 3.4, 0.0], [1.0, 4.0, 0.0], [0.0, 4.6, 0.0], [-1.0, 5.2, 0.0], [-2.0, 5.2, 0.0],
             [-3.0, 5.4, 0.0], [-4.5, 5.6, 0.0], [-6.0, 6.0, 0.0]]}}
    go = lambda: fire_world_run(watcher=ArmsWatcher, kind=ArmsWorld, foe_until=1e9, fight=True, walk=0.15, shield=0.03,
                                body=0.01, rounds=((3, 0), (4, 0)), ways=way, foe=(-0.5, 6.4, 1.0), tells=False)
    w, lv = go()
    with put_back():
        level.LevelAnswer.hasty = lambda self: False
        w2, lv2 = go()
    n = lv.summary()["way file"]["walked"][0]
    assert [p[0] for p in w.passed] == [9, 12] and not w.blown and n.get("chained", 0) >= 3, (w.passed, w.blown, n)
    assert w2.blown >= 3 and (not w2.passed[1:] or w2.passed[1][1] > w.passed[1][1] + 5.0), (w2.passed, w2.blown)

    class RiderWatcher(RamWatcher):
        rides = True
    ride = lambda watcher, foe: fire_world_run(watcher=watcher, kind=RamWorld, ram_from=1e9, foe_until=1e9, fight=True,
                                               foe=foe, limit=100.0, walk=0.15, shield=0.02, body=0.01)
    (far, fv), (foot, ov), (near, nv) = ride(RiderWatcher, (-1.5, 9.5, 1.0)), ride(RamWatcher, (-1.5, 9.5, 1.0)),         ride(RiderWatcher, (0.5, 4.5, 1.0))
    # (its fights begin only once it is RIDER_NEAR or less away)
    first = lambda v: [f["nearest"] for f in v.summary()["vitality"]["fights"]]
    assert foot.fired and max(first(ov)) > sight.RIDER_NEAR and near.fired and         all(a <= sight.RIDER_NEAR for a in first(fv)), (foot.fired, near.fired, first(fv), first(ov))
    return "volume 12 at %.0f s and no blow; without the rule: %d blows, %s; a rider fought from %s away, one on foot from "         "%.1f" % (w.passed[1][1], w2.blown, "at %.0f s" % w2.passed[1][1] if w2.passed[1:] else "not in 300 s",
                  "%.1f" % max(first(fv)) if first(fv) else "-", max(first(ov)))


class SightPlanner:
    """The planner's process: every enemy asked for is hidden for the first HIDDEN looks and seen from then on; there is no way
    anywhere."""
    problem = None

    def __init__(self, hidden):
        self.hidden, self.looks, self.ways, self.answers = hidden, 0, [], {}

    def ask(self, request):
        n = len(self.answers) + 1
        if "eye" in request:
            self.looks += 1
            self.answers[n] = {"id": n, "sees": [self.looks > self.hidden] * len(request["at"])}
        else:
            self.ways.append(request)
            self.answers[n] = {"id": n, "way": None, "whole": False, "why": "no way", "seconds": 0.1}
        return n

    def answer(self, number):
        return self.answers.get(number)

    take = answer


class AmbushPlanner(SightPlanner):
    """SightPlanner with a way of three places to every enemy. With OUT the enemy comes out, and is seen, once the unit's
    report says that it waits for it."""
    def __init__(self, out):
        super().__init__(1e9)
        self.out, self.level = out, None

    def ask(self, request):
        n = super().ask(request)
        if "eye" in request:
            waits = self.level is not None and any("behind something" in r["what"] for r in self.level.rows)
            self.answers[n]["sees"] = [self.out and waits] * len(request["at"])
        elif "box" not in request:
            self.answers[n].update(way=[[3.0, 3.2, 1.0, "walk"], [3.0, 5.0, 1.0, "walk"], [3.0, 6.9, 1.0, "walk"]], whole=True,
                                   why=None, length=5.0, left=0.0)
        return n


def ambush_run(out, times=stands.AMBUSH_TIMES):
    """A stand for the end of an enemy behind something: (the world, [(second, how near the enemy was)] on ways to it, the
    seconds the way waited for it, those the wait was given up)."""
    planner, near, begin, step = AmbushPlanner(out), [], level.LevelAnswer.__init__, level.LevelAnswer.read_vitals

    def noted(self, *a, **k):
        begin(self, *a, **k)
        self.planner, planner.level = planner, self

    def read(self, second):
        got = step(self, second)
        foes = [o["distance"] for o in self.others if not o["peace"]]
        if foes and self.kept is not None and self.kept["volume"] is None:
            near.append((second, min(foes)))
        return got
    with put_back():
        level.LevelAnswer.__init__, level.LevelAnswer.read_vitals = noted, read
        change(AMBUSH_TIMES=times)
        w, lv = fire_world_run(watcher=FightWatcher, kind=SquadWorld, foe_until=1e9, fight=True, foe=(3.0, 7.5, 1.0),
                               shield=1.0, foe_shield=0.0, limit=200.0)
    return w, near, *([r["run second"] for r in lv.rows if words in r["what"]] for words in (
        "behind something: the way to it waits", "did not come out in"))


@check
def level_ambush():
    """A way to an enemy behind something is stopped within AMBUSH_NEAR of it and the view turned to it. One that comes out is
    fought from there; one that does not ends the way after AMBUSH_FOR seconds, AMBUSH_TIMES in all, and only then is it
    walked up to. Without the rule the first way leads on, to where it strikes."""
    least = stands.AMBUSH_NEAR - 2.2
    w, near, waits, ends = ambush_run(True)
    came = min(d for _, d in near)
    assert len(waits) == 1 and not ends and w.foe_gone is not None and [q[0] for q in w.passed] == [9, 12] and came >= least, (
        waits, ends, w.foe_gone, came)
    gone = w.foe_gone
    _, near, waits, ends = ambush_run(False)
    kept_off = min(d for t, d in near if t <= ends[-1])
    assert len(waits) == stands.AMBUSH_TIMES == len(ends) and kept_off >= least and all(
        stands.AMBUSH_FOR - 0.5 <= b - a <= stands.AMBUSH_FOR + 2.5 for a, b in zip(waits, ends)), (waits, ends, kept_off)
    _, near, none, _ = ambush_run(False, times=0)
    # (the made-up enemy strikes from 3.6 on: the unit turns back there)
    without = min(d for _, d in near)
    assert not none and without < kept_off - 0.5, (none, without, kept_off)
    return "let come from %.1f away, gone at %.0f s; one that stays hidden: %d waits of %g s, no nearer than %.1f; without the " \
        "rule %.1f" % (came, gone, len(waits), stands.AMBUSH_FOR, kept_off, without)


def sight_run(planner, high=1.0, limit=300.0):
    """A stand for the end of an enemy HIGH up, with this planner or none."""
    begin = level.LevelAnswer.__init__

    def noted(self, *a, **k):
        begin(self, *a, **k)
        self.planner = planner
    with put_back():
        level.LevelAnswer.__init__ = noted
        return fire_world_run(watcher=FightWatcher, kind=SquadWorld, foe_until=1e9, fight=True, foe=(3.0, 6.5, high),
                              shield=0.0, foe_shield=0.0, limit=limit)


@check
def level_sight():
    """Checks that the unit asks for a way to a hidden enemy and fires its first burst more than 20 seconds later
    than it does without the planner. Once the enemy is gone the wait for the squad's end passes."""
    def first(lv):
        return min([r["run second"] for r in lv.rows if "a burst" in r["what"]] or [1e9])
    planner = SightPlanner(160)
    (w, lv), (blind, lv2) = sight_run(planner), sight_run(None)
    got = lv.summary()["sights"]
    assert w.foe_gone is not None and blind.foe_gone is not None and [p[0] for p in w.passed] == [9, 12], (w.foe_gone, w.passed)
    assert first(lv) > first(lv2) + 20.0 and got[0] == planner.looks and got[2] >= 159 and got[1] > 0, (
        first(lv), first(lv2), got)
    hunts = [q for q in planner.ways if "box" not in q]
    assert hunts and hunts[0]["to"][:2] == [3.0, 6.5], planner.ways
    text = "\n".join(player_report.level_text(dict(lv.summary(), rows=lv.rows)))
    assert "which enemies the unit can see" in text, text
    return "hidden for %d reads: the first burst at %.0f s (%.0f s with no such answers), a planned way to it asked for %d " \
        "times" % (got[2], first(lv), first(lv2), len(hunts))


@check
def level_sight_height():
    """An enemy well above the unit's floor is fought when the planner says it is seen, and only then. One at touching distance
    counts as seen even when called hidden on the unit's floor, but not under it."""
    (seen, _), (hidden, _), (untold, lv) = (sight_run(p, 4.0, 150.0) for p in (SightPlanner(0), SightPlanner(1e9), None))
    assert seen.foe_gone is not None and hidden.foe_gone is None and untold.foe_gone is None and not lv.fights, (
        seen.foe_gone, hidden.foe_gone, untold.foe_gone)
    lv.planner = SightPlanner(0)
    lv.sight, lv.last_second = {5: {"sees": False, "at": 9.0, "seen": -1e9}, 7: {"sees": True, "at": 9.5, "seen": 9.5}}, 10.0
    assert lv.in_sight({"index": 5, "distance": 1.2, "height": 0.1}) and \
        not lv.in_sight({"index": 5, "distance": 1.2, "height": -1.0}) and \
        lv.in_sight({"index": 6, "distance": 1.2, "height": -1.0})
    lv.others = [dict(o, kind=0, peace=False, body=1.0) for o in (
        {"index": 7, "distance": 3.0, "height": 3.0}, {"index": 7, "distance": 1.0, "height": 3.0},
        {"index": 7, "distance": 6.0, "height": -5.5}, {"index": 5, "distance": 3.0, "height": 3.0})]
    assert [o["distance"] for o in lv.enemies()] == [3.0], lv.enemies()
    return "one three higher gone at %.0f s when seen, never fought when not" % seen.foe_gone
