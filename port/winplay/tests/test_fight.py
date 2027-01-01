"""port/winplay/tests/test_fight.py checks how the automated player fights in a simulated level.
Start with level_fight for a fight from start to finish. level_vitality checks health, shields and deaths.
level_load covers weapons, level_backing covers enemies that strike at close range, level_throw covers
grenades and level_aside covers vehicles that try to ram the player.
For report entries with missing times, see wait_without_entry and fight_endings.
For how the player converts gamepad reads to game ticks, see steps_in_ticks."""

import copy
import math
import os
import re
import struct
import types

from winplay import geometry, level_report, memory
from winplay.player import aim, arms, common, fight, level, movers, sight, view, vitals
from winplay.tests.support import change, check, put_back, scratch_folder
from winplay.tests.level_worlds import still_answer
from winplay.tests.worlds import DEFAULT_BOXES, DeviceWorld, level_report_text, stand_in_ways
from winplay.tests.fight_worlds import (
    FAR, VIEW, ArmsWatcher, ArmsWorld, FightWatcher, FightWorld, SquadWorld, UnitWatcher, at_east, beside_enemy,
    enemy_to_east, fire_world_run, quiet_answer, track_east)


@check
def wait_without_entry():
    """A wait with no entry time gives the closest distance, or says there was no reading."""
    hop = {"script": 1, "index": 2, "extents": [1, 2, 3], "distance": 5, "read at": 1}
    lines = level_report.waits_text({"hops": [hop, dict(hop, nearest=0)], "distances": [], "left alone": []})
    assert "never inside (the walk never read)" in lines[0]
    assert "never inside (the unit's center 0.00 from its middle at the nearest)" in lines[1]


@check
def fight_endings():
    """Hunts, retreats and fights keep the time column even when the run ends first."""
    for reason, second, text in ((None, None, "still going at -"), ("gone", None, "gone at -"),
                                 ("gone", 0, "gone at 0.0 s"), ("gone", 2.75, "gone at 2.8 s")):
        assert level_report.ending_text({"ended": reason, "to": second}) == text


@check
def level_vitality():
    """Check how the player records hits and deaths and how the report gives their counts and locations.
    The player reads health and shields for its own unit and nearby units through the object headers.
    This level has one enemy and one ally nearby. Each hit records the nearest enemies' distances, heights
    and positions. A return to a checkpoint after the readings counts as a death. The death record keeps
    the last reading near the player's lowest health."""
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
    text = level_report_text(lv.summary(), lv.rows)
    assert "death at" in text and "enemies within 5, 10, 20: 1, 1, 1" in text and \
        "(a biped, " in text and "the retreat off" in text, text
    for index, limit in enumerate(level_report.UNIT_DISTANCES):
        counts = vitals.counts_within([{"distance": limit}, {"distance": limit + 0.01}])
        assert counts[index] == 1
    assert "normally every" in text and "near fast-moving vehicles" in text
    assert "the last reading near the lowest body vitality at %.1f s" % lowest["second"] in text
    return "%d death(s), the foe %.1f away at the last read" % (w.deaths, near[0][0])


@check
def level_struck():
    """Check that the report of a death says who struck the unit last.
    The game keeps that record in the unit. When the unit disappears, the player keeps checking its old handle
    for up to six seconds after the last reading of the unit.
    Each of the four entries in RECORD is (game time, total damage, object handle, player). An empty record adds no words
    to the report."""
    class Struck(UnitWatcher):
        gone, record = False, [(900, 0.4, 0x00090002, -1), (960, 2.5, 0x000a0003, -1), (-1, 0.0, -1, -1), (30, 0.1, 0x00050001, 0)]

        def value(self, spec):
            return -1 if self.gone and spec[0] == common.PLAYER_UNIT_HANDLE else UnitWatcher.value(self, spec)

        def read_at(self, address, size):
            idx, at = self.split_address(address)
            if idx == 1 and at == vitals.UNIT_STRIKES:
                return b"".join(struct.pack("<ifii", *q) for q in self.record)
            if size == 4 and at == 0:
                return struct.pack("<I", 0xe1230000 + (idx + 1))
            if self.gone and idx == 1 and at == common.OBJECT_VITALITY:
                return struct.pack("<4f", 1.0, 1.0, 0.0, 0.0)
            return UnitWatcher.read_at(self, address, size)

    def answer_after_death(record=None):
        """Simulate the loss of the player's unit and return the level answer and its death record."""
        _, lv = fire_world_run(watcher=Struck, retreat=False, limit=40.0)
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

    def death_text(answer, death):
        """Return the vitality report with just this death in its list."""
        summary = dict(answer.summary()["vitality"], deaths=[death])
        return "\n".join(level_report.vitality_text(summary))

    lv, d = answer_after_death()
    s = d["struck"]
    assert s["after"] and s["body"] == 0.0 and [(q["index"], q["ago"]) for q in s["by"]] == [(3, 0), (2, 60), (1, 930)] and \
        s["by"][0]["kind"] == 1 and s["by"][0]["amount"] == 2.5 and s["by"][2]["itself"] and s["by"][0]["definition"] == 4, s
    text = death_text(lv, d)
    assert "hurt last by a vehicle 3 (definition 0x4) 2.0 away of its own side 2.50 in all, " in text and "itself or its fall" in text \
        and "2.0 s before" in text, text
    lv, d = answer_after_death([(-1, 0.0, -1, -1)] * 4)
    assert d["struck"]["by"] == [] and "hurt last" not in death_text(lv, d), d
    return "a vehicle's stroke of 2.5 read after the death, an enemy's 2 s before it, the unit's own; an empty record told as none"


def fight_run(fight=True, **kw):
    """A walk past an enemy that is there for good unless it is shot: the world, the level answer, the fights' records."""
    w, lv = fire_world_run(watcher=FightWatcher, kind=FightWorld, foe_until=1e9, fight=fight, **kw)
    return w, lv, lv.summary()["vitality"]["fights"]


@check
def level_fight():
    """Check a whole fight and what the report says of it.
    A fight begins with an enemy near, or with one in range within eight seconds of a hit on the unit.
    The player turns the view at the enemy
    and holds the trigger in bursts until it is gone. Then the walk goes on. The unit does not die, and it does die when
    the player only walks."""
    w, lv, fights = fight_run()
    bursts = sum(f["bursts"] for f in fights)
    assert w.foe_gone is not None and w.deaths == 0 and w.passed_waits() == [9, 12], (
        w.foe_gone, w.deaths, w.passed, fights)
    assert fights and sum(f["gone"] for f in fights) == 1 and bursts >= 3 and all(f["ended"] for f in fights) and \
        w.hits >= 0.8 * w.fired, (fights, w.hits, w.fired)
    text = level_report_text(lv.summary(), lv.rows)
    assert "1 enemies gone" in text and "fight at" in text and "a burst at" in text, text
    # The total includes fights beyond the thirty detailed lines.
    sample = dict(fights[0], bursts=1, looks=2, gone=3, taken=0.25, **{"let be": 4})
    lines = level_report.vitality_text(dict(lv.summary()["vitality"], fights=[sample] * 31))
    assert sum("fight at" in line for line in lines) == 30
    assert any("31 fights, 31 bursts, 62 look pushes, 93 enemies gone, 7.75 of their vitality taken, 124 let be" in line
               for line in lines)
    w2, _, fights2 = fight_run(fight=False, retreat=False)
    assert w2.deaths >= 1 and w2.fired == 0 and not fights2, (w2.deaths, w2.fired)
    return "the enemy gone at %.0f s after %d bursts (%d of %d reads told), 0 deaths (without the fight %d)" % (
        w.foe_gone, bursts, w.hits, w.fired, w2.deaths)


@check
def level_fight_not():
    """No fight with a unit whose team is at peace with the player's by the level's table, whatever its team. An enemy that no
    burst tells on (a wall between) is let be, and the walk goes on. Nothing is fired past a unit at peace that stands in the
    line."""
    w, lv, fights = fight_run(peace=6, shield=0.0)
    assert w.fired == 0 and not fights and w.passed_waits() == [9, 12] and \
        not any(any(r[5]) for r in lv.vital_rows), (w.fired, fights, w.passed)
    w, _, walled = fight_run(wall=True, shield=0.0)
    assert w.fired and sum(f["let be"] for f in walled) >= 1 and w.passed_waits() == [9, 12], (walled, w.passed)
    w, _, behind = fight_run(ally=True, shield=0.0)
    held = sum(f.get("ally in the line", 0) for f in behind)
    assert w.fired == 0 and held and w.passed_waits() == [9, 12], (w.fired, behind, w.passed)
    return "a walled one let be after %d bursts; %d held for an ally" % (sum(f["bursts"] for f in walled), held)


@check
def level_fight_begins():
    """Check when the player starts a fight and when it stops following a target that moves out of starting range.
    The player can fight once it pursues or passes a wait, stands for a script or resumes from a save.
    Units can stand together in the opening scene before the level
    assigns their teams. The player ignores a unit with almost no health unless a door hunt marks it for a finishing blow.
    It keeps fighting a more distant enemy
    while its shots do damage and stops after a time without damage."""
    lv = beside_enemy(0.5)
    step = lambda: lv.fight_step(VIEW, None, 10.0, 10.0, at_east(0.0))
    lv.hops = []
    assert not step() and not lv.fights, lv.fights
    lv.hops, lv.others[0]["body"] = [{"index": 27}], 0.001
    assert not lv.enemies() and not step() and not lv.fights, lv.fights
    lv.others[0]["body"] = 1.0
    assert step() and len(lv.fights) == 1, lv.fights
    lv.others[0].update({"distance": 5.0, "at": [5.0, 0.0, 1.0]})
    lv.hit_at, lv.fight["effective at"] = None, 9.0
    assert step() and lv.fight is not None
    lv.fight["effective at"] = 5.0
    assert not step() and lv.fight is None


@check
def level_fight_trigger():
    """Check that a push asks to keep the trigger held, however long a frame takes.
    A push only asks for the hold and gives its own length in game ticks. The view points straight at the enemy,
    2.5 units east of the player and 0.6 below eye level."""
    for frame in (0.0, 0.8, 0.03):
        lv, pushes = beside_enemy(2.5), []
        lv._push = lambda view, pad, now, second, r, kind, steps, note, **extra: pushes.append((steps, extra.get("hold")))
        here = dict(at_east(0.0), direction=[0.9724, 0.0, -0.2334])
        assert lv.fight_step(types.SimpleNamespace(inverted=False, frame_time=frame), None, 10.0, 10.0, here)
        steps, hold = pushes[-1]
        assert hold and steps[-1][2].endswith("t"), (frame, pushes)


@check
def steps_in_ticks():
    """Check that a push's times in gamepad reads are sent as game ticks while frames are fast.
    One read becomes two ticks when the frame time is positive and below two ticks. Otherwise the times stay in reads.
    Times given in ticks or seconds never change."""
    class Pad:
        def play(self, now, steps):
            self.got = [step[1:3] + step[4:] for step in steps]
            return [step[0] for step in steps]

    a = view.ViewAnswer(0.0, 1.0, (0, 1))
    as_given = [("press", ["x-button", "4r"]), ("stick", ["left", "0", "0"], "+12r"), ("press", ["y-button", "3t"], "+20t"),
                ("press", ["b-button", "0.5"], "+0.2")]
    steps, got = copy.deepcopy(as_given), {}
    for frame_time in (0.0, 0.2, 0.025):
        a.frame_time = frame_time
        pad = Pad()
        a._step(pad, 0.0, steps, "a push")
        assert steps == as_given, steps
        got[a.frame_time] = pad.got
    assert got[0.0] == got[0.2] == as_given, got
    assert got[0.025] == [("press", ["x-button", "8t"]), ("stick", ["left", "0", "0"], "+24t"), as_given[2],
                          as_given[3]], got[0.025]
    return "4 reads are 8 ticks at 40 frames a second and stay reads at 5; ticks and seconds are left as they are"


def arms_run(**kw):
    """Run a walk past an enemy with the two weapons of an ArmsWorld. Return the world and the level answer.
    ROUNDS among the arguments gives the loaded and the spare rounds of each weapon."""
    return fire_world_run(watcher=ArmsWatcher, kind=ArmsWorld, foe_until=1e9, fight=True, **kw)


def loads_of(lv):
    """The level answer's rows on a load of the weapon in hand."""
    return [r for r in lv.rows if "the weapon in hand loaded" in r["what"]]


@check
def level_load():
    """A weapon with nothing loaded and rounds to spare is taken in hand between fights and loaded, and a load that does not
    come is given up. On a way that is run, only at a rest or with no round loaded in either weapon. The live table has
    each row with the rounds held."""
    w, lv = arms_run(rounds=((20, 40), (0, 108)), fills=36, foe=FAR)
    a = lv.summary()["vitality"]["arms"]
    assert w.held_weapons[1][1] == [36, 72] and w.held_weapons[0][1] == [20, 40] and w.filled == 1 and \
        a["loaded"] == 1 and a["swaps"] == 1 and w.passed_waits() == [9, 12], (w.held_weapons, a, w.passed)
    text = level_report_text(lv.summary(), lv.rows)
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
    w2, lv2 = arms_run(rounds=((20, 40), (0, 108)), fills=0, foe=FAR)
    tries = len(loads_of(lv2))
    assert w2.passed_waits() == [9, 12] and arms.LOADS <= tries <= 4 * arms.LOADS, (w2.passed, tries)
    routes = {9: [[1.5, 1.0, 0.0], [3.0, 2.0, 0.0]],
              12: [[1.0, 3.0, 0.0], [-2.0, 4.0, 0.0], [-6.0, 6.0, 0.0]]}
    line = stand_in_ways(routes, start=(0.0, 0.0, 1.0, 0.0), runs={9, 12})
    early = []
    for loaded in (0, 20):
        w3, lv3 = arms_run(rounds=((loaded, 40), (0, 108)), fills=36, foe=FAR, ways=line)
        early.append(min(r["run second"] for r in loads_of(lv3)) < w3.passed[0][1])
    assert early == [True, False], early
    # The retry delay expires at its deadline. An increase in loaded rounds clears it early and counts once.
    lv = quiet_answer()
    weapon = {"index": 5, "loaded": 0, "spare": 10}
    lv.arms = {"held": [weapon]}
    lv.loads = {5: {"loaded": 0, "until": 10.0}}
    assert not lv.short_arms(9.0, 0.5)
    assert lv.short_arms(10.0, 0.5) == [weapon] and not lv.loads and lv.reloads == 0
    lv.loads[5] = {"loaded": 0, "until": 20.0}
    weapon["loaded"], weapon["spare"] = 10, 0
    assert not lv.short_arms(11.0, 0.5) and not lv.loads and lv.reloads == 1
    return "a weapon loaded at the first try, one that does not load left after %d" % tries


@check
def level_few_rounds():
    """A weapon of few rounds is fired pull by pull at an enemy in reach, and no trigger stays held once the fight is over."""
    w, lv = arms_run(rounds=((36, 72), (0, 0)), fills=36, shield=0.05, body=0.02, hit=0.25)
    pulled = [r["what"] for r in lv.rows if "(a pull)" in r["what"]]
    assert w.foe_gone is not None and pulled and not w.downs and not lv.trigger_may_be_on, (w.foe_gone, pulled, w.downs)
    told = lv.summary()["vitality"]["arms"]["told"]
    assert told, told
    weapons, _distances, _bursts, rounds, taken = zip(*told)
    assert weapons[0] == 10 and sum(rounds) > 0 and sum(taken) > 0.5, told
    return "%d pulls" % len(pulled)


def stood(enemy_shield, seconds, body=1.0, away=4.5, player_shield=0.2, magazine=None, sees=None, back=False, came=True):
    """Fight for SECONDS and return the pushes, how each fight ended and the level answer.
    The enemy stands AWAY from the player. BODY and MAGAZINE give the player's health and rounds.
    SEES sets enemy visibility. BACK runs the retreat step when the fight step returns false.
    CAME supplies a track to follow back."""
    lv, pushes = quiet_answer(), []
    lv._push = lambda view, pad, now, second, r, kind, steps, note, **extra: pushes.append(note)
    lv.hops, lv.stand_for, lv.shielded, lv.grenades = [{"index": 27}], [40, 0.0], {4}, 0
    lv.track = track_east(10, -9.0) if came else []
    lv.others = [enemy_to_east(away, enemy_shield, body=0.6)]
    if magazine is not None:
        lv.arms = {"slot": 0, "held": [{"index": 9, "slot": 0, "loaded": magazine, "spare": 0}]}
        lv.with_rounds, lv.most_loaded = {9}, {9: magazine}
    for t in range(10, 10 + seconds):
        now = float(t)
        lv.last_second = lv.hit_at = now
        lv.vital = {"second": now, "body": body, "shield": player_shield, "max shield": 1.0, "place": None}
        if sees is not None:
            lv.sight[4] = {"sees": sees, "at": now, "seen": now if sees else -1e9}
        # The enemy loses 0.03 each second so each burst counts as effective.
        # Four counted misses in a row make the player leave the enemy alone.
        lv.others[0]["body"] -= 0.03
        if not lv.fight_step(VIEW, None, now, now, at_east(0.0)) and back:
            lv.retreat_step(VIEW, None, now, now, at_east(0.0))
    return pushes, [f["ended"] for f in lv.fights], lv


@check
def level_finish():
    """The unit delays retreat for up to FINISH_MOST seconds to try to finish a nearby enemy whose shield is down.
    It skips this delay when its body is low. With no place to go back to the fight goes on.
    One 10 away is not fired at, seen or not, and no grenade is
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
    near, far, hidden = [stood(0.0, 4, away=away, player_shield=1.0, magazine=36, sees=sees)[0]
                         for away, sees in ((6.0, True), (10.0, True), (10.0, False))]
    assert len(near) >= 3 and all("a pull" in p for p in near) and not far and not hidden, (near, far, hidden)
    assert not any("grenade" in p for p in down + long)
    return "finished for %d pushes with the shield low" % len(long)


class StrikeWorld(FightWorld):
    """FightWorld whose unit of another team walks toward the player's unit at PACE per second while within 9.
    At touching distance it kills with one stroke, whatever the shield."""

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
    """An enemy with a shield, which kills with one stroke at touching distance and walks at the unit, can start a fight
    within FIGHT_FAR, the unit walking away from it once it is within KEEP_OFF. It is gone and the unit
    never touched; with neither distance kept the unit is killed. One that no burst reaches begins one such fight, not
    one after the other. FIGHT_FAR lies within the range that enemies are looked for in."""
    assert common.LEVEL_FIGHT_NEAR < fight.FIGHT_FAR <= common.LEVEL_FIGHT_RANGE, fight.FIGHT_FAR
    go = lambda: fire_world_run(watcher=FightWatcher, kind=StrikeWorld, foe_until=1e9, fight=True, foe=(1.5, 8.5, 1.0),
                                limit=200.0, hit=0.015)
    w, lv = go()
    s = lv.summary()["vitality"]
    assert w.deaths == 0 and w.foe_gone is not None and w.passed_waits() == [9, 12] and \
        sum(f.get("backed", 0) for f in s["fights"]) >= 1 and s["fights"][0]["nearest"] > common.LEVEL_FIGHT_NEAR and \
        any("backing away" in r["what"] for r in lv.rows), (w.deaths, w.foe_gone, w.passed, w.near, s["fights"])
    with put_back():
        change(FIGHT_FAR=common.LEVEL_FIGHT_NEAR, KEEP_OFF=0.0)
        w2, _ = go()
    assert w2.deaths >= 1, (w2.deaths, w2.near)

    class WalledWorld(SquadWorld):
        """An enemy with a shield behind a wall, 5.5 from the unit."""

        def read(self):
            SquadWorld.read(self)
            u = self.unit()
            self.foe = [u[0], u[1] + 5.5, u[2]]
    _, lv3 = fire_world_run(watcher=FightWatcher, kind=WalledWorld, foe_until=1e9, fight=True, limit=260.0,
                            shield=0.0, wall=True)
    s3 = lv3.summary()["vitality"]
    assert len(s3["fights"]) == 1 and s3["fights"][0]["let be"] == 1 and s3["hunts"] and s3["hunts"][0]["pushes"] >= 1, (
        s3["fights"], s3["hunts"])
    return "gone at %.0f s, never nearer than %.1f; without the rule %d death%s; one behind a wall: %d bursts, then walked to" % (
        w.foe_gone, w.near, w2.deaths, "" if w2.deaths == 1 else "s", s3["fights"][0]["bursts"])


@check
def level_throw():
    """Check that grenades shorten a fight against a shielded enemy in view.
    The enemy must be between THROW_NEAR and LEVEL_THROW_FAR away. The player throws at most three grenades
    per fight, at least 5 seconds apart. It throws no grenade if a friendly unit is within 3.0 of the target
    or if the lone enemy has lost its shield."""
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
    text = level_report_text(lv.summary(), lv.rows)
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
            a = math.radians(77.0 * n)
            c, s = math.cos(a), math.sin(a)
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
        return FightWatcher.objects(self, types, most) + [(4, 1, self.object_address(4))]

    def read_at(self, address, size):
        w = self.world
        idx, at = self.split_address(address)
        if at == common.OBJECT_PARENT:
            return struct.pack("<i", 0x00070004 if idx == 2 and self.rides else -1)
        if idx != 4:
            return FightWatcher.read_at(self, address, size)
        if at == memory.UNIT_CENTER:
            return struct.pack("<3f", *w.ram)
        if at == common.OBJECT_VITALITY:
            return struct.pack("<4f", 1.0, 0.0, 1.0, 0.0)
        if at == common.OBJECT_TEAM:
            return struct.pack("<h", 2)
        return None


@check
def dodge_clearance():
    """Dodging across the path takes more reads than stepping away on the same side, in either direction."""
    lv, pushes = still_answer(), []
    lv.vital = {"place": [6, 0, 0]}
    lv.riding = lambda u, second: False
    lv.movers = {1: {"second": 10.0, "at": [0, 0, 0], "v": [6, 0], "speed": 6.0, "peace": False}}
    lv.pace = lambda: 0.25
    lv.walk_by = lambda view, pad, now, second, r, want, reads, what, **kw: pushes.append(reads)
    for side in (1, -1):
        lv.current_way = {"volume": 1, "at": 0, "places": [[6, 2 * side, 0]], "runs": [False]}
        for offset in (0.25, 0.0, -0.25):
            r = {"unit center": [6, offset * side, 0], "direction": [1, 0, 0]}
            assert lv.dodge_step(None, None, 0.0, 10.0, r)
    assert pushes == [7, 8, 9, 7, 8, 9], pushes


@check
def level_aside():
    """Check that the unit steps aside from a vehicle that comes at it, by a push across the vehicle's way.
    The player takes the vehicle's way and speed from its places. The unit is struck less often than without the rule,
    passes both volumes, and the report counts the steps. A slow vehicle, and one that will pass wide, are let go by.
    The second half plays a way that is run and then a "dash" way, where the unit's own speed counts too."""
    go = lambda **kw: fire_world_run(watcher=RamWatcher, kind=RamWorld, foe_until=0.0, limit=240.0, walk=0.15, **kw)
    w, lv = go()
    with put_back():
        change(MOVER_FAST=1e9)
        w2, lv2 = go()
    s = lv.summary()["vitality"]
    assert s["dodged"] >= 3 and w.rams * 2 <= w2.rams and w2.rams >= 4 and not lv2.dodged, (
        s["dodged"], w.rams, w2.rams, s["dodges"][:6])
    assert w.passed_waits() == [9, 12], w.passed
    d = s["dodges"][0]
    assert abs(d["speed"] - 6.0) < 1.0 and d["seconds"] <= movers.MOVER_SOON and abs(d["aside"]) < movers.MOVER_WIDE and \
        d["after"], d
    text = level_report_text(lv.summary(), lv.rows)
    assert "stepped aside from a vehicle that came: %d times" % s["dodged"] in text and "aside, " in text, text
    _, lvs = go(speed=2.0)
    assert not lvs.dodged, lvs.dodges
    # coming() asked by hand: a vehicle 8 away along x at 6 a second is level with the unit in 1.3 s.
    # The unit is then 0.5 to the left of the vehicle's path.
    lv.movers = {4: {"second": 10.0, "at": [0.0, 0.0, 0.0], "v": [6.0, 0.0], "speed": 6.0, "away": 8.0, "peace": False}}
    when, aside, _ = lv.coming([8.0, 0.5, 0.0], 10.0)
    assert abs(when - 8.0 / 6.0) < 1e-6 and abs(aside - 0.5) < 1e-6, (when, aside)
    assert lv.coming([8.0, -2.5, 0.0], 10.0) is None and lv.coming([-3.0, 0.0, 0.0], 10.0) is None and \
        lv.coming([8.0, 0.5, 5.0], 10.0) is None and lv.coming([8.0, 0.5, 0.0], 12.0) is None
    # With a vehicle nearby, the unit keeps the stick over across several pushes on a running route.
    # Check that at least one push is short enough to let the unit step aside soon.
    way = stand_in_ways({
        12: [[2.4, 2.6, 0.0], [1.0, 4.0, 0.0], [-1.0, 5.2, 0.0], [-3.0, 5.4, 0.0], [-4.5, 5.6, 0.0], [-6.0, 6.0, 0.0],
             [-7.5, 6.6, 0.0], [-9.0, 7.6, 0.0], [-10.4, 8.8, 0.0], [-11.6, 10.2, 0.0], [-12.6, 11.8, 0.0]]}, runs={12})
    boxes = {9: DEFAULT_BOXES[9], 12: ((-12.6, 11.8, 0.8), 30.0, (1.2, 0.8, 2.0), common.VOLUME_NONE)}
    w3, lv3 = go(ways=way, boxes=boxes, every=8.0)
    n3 = lv3.summary()["way file"]["walked"][0]
    pushes = [int(re.search(r"\((\d+) reads", q["what"]).group(1)) for q in lv3.rows if "places" in q["what"] and
              "in one push" in q["what"]]
    assert n3.get("dashed", 0) >= 2 and w3.passed_waits() == [9, 12] and min(pushes) <= common.WARY_READS, (
        n3, w3.passed, pushes)
    # On a dash way: the unit's own speed counts. One that follows the unit no faster than it goes itself never
    # comes, one 1.4 to the side goes by, one the unit runs toward comes sooner than at a unit that stands
    lv.movers = {4: {"second": 10.0, "at": [0.0, 0.0, 0.0], "v": [6.0, 0.0], "speed": 6.0, "away": 4.0, "peace": False}}
    dash = lambda u, own: lv.coming(u, 10.0, movers.DASH_WIDE, movers.DASH_SOON, own)
    assert dash([4.0, 0.5, 0.0], (6.0, 0.0)) is None and dash([4.0, 1.4, 0.0], (0.0, 0.0)) is None and \
        abs(dash([4.0, 0.5, 0.0], (2.0, 0.0))[0] - 1.0) < 1e-6 and abs(dash([4.0, 0.5, 0.0], (-2.0, 0.0))[0] - 0.5) < 1e-6
    w4, lv4 = go(ways=dict(way, dashes={12}), boxes=boxes, every=8.0)
    passage_time = lambda q, name: next(p[1] for p in q.passed if p[0] == name)
    assert w4.passed_waits() == [9, 12] and lv4.dodged <= lv3.dodged and w4.rams <= w3.rams + 1, (
        w4.passed, lv4.dodged, lv3.dodged, w4.rams, w3.rams)
    return "%d passes, struck %d times, %d steps aside; without: %d passes, struck %d times; on a run way %d of %d pushes " \
        "with the stick kept over, %d steps aside, struck %d times, there at %.0f s; on a dash way %d, %d, %.0f s" % (
            w.runs, w.rams, s["dodged"], w2.runs, w2.rams, n3["dashed"], n3["pushes"], lv3.dodged, w3.rams,
            passage_time(w3, 12), lv4.dodged, w4.rams, passage_time(w4, 12))


def check_rider_range():
    """Check that fights with a rider start within RIDER_NEAR and return the starting distances for riders and walkers."""
    class RiderWatcher(RamWatcher):
        rides = True

    def ride(watcher, foe):
        """Run a fight against a rider or an enemy on foot with the vehicle stationary."""
        return fire_world_run(watcher=watcher, kind=RamWorld, ram_from=1e9, foe_until=1e9, fight=True,
                              foe=foe, limit=100.0, walk=0.15, shield=0.02, body=0.01)

    far_position = (-1.5, 9.5, 1.0)
    _, far_answer = ride(RiderWatcher, far_position)
    foot, foot_answer = ride(RamWatcher, far_position)
    near, _ = ride(RiderWatcher, (0.5, 4.5, 1.0))

    def nearest_distances(answer):
        """Return the distance to the nearest enemy when each fight begins."""
        return [f["nearest"] for f in answer.summary()["vitality"]["fights"]]

    riding, walking = nearest_distances(far_answer), nearest_distances(foot_answer)
    assert foot.fired and max(walking) > sight.RIDER_NEAR and near.fired and \
        all(a <= sight.RIDER_NEAR for a in riding), (foot.fired, near.fired, riding, walking)
    return riding, walking


@check
def level_no_round():
    """Check that a unit out of ammunition passes enemies without striking and covers several places per push.
    A separate run checks when an armed unit starts fighting a rider."""
    way = stand_in_ways({
        12: [[2.4, 2.6, 0.0], [1.8, 3.4, 0.0], [1.0, 4.0, 0.0], [0.0, 4.6, 0.0], [-1.0, 5.2, 0.0], [-2.0, 5.2, 0.0],
             [-3.0, 5.4, 0.0], [-4.5, 5.6, 0.0], [-6.0, 6.0, 0.0]]})
    go = lambda: fire_world_run(watcher=ArmsWatcher, kind=ArmsWorld, foe_until=1e9, fight=True, walk=0.15, shield=0.03,
                                body=0.01, rounds=((3, 0), (4, 0)), ways=way, foe=(-0.5, 6.4, 1.0), tells=False)
    w, lv = go()
    with put_back():
        level.LevelAnswer.hasty = lambda self: False
        w2, _ = go()
    n = lv.summary()["way file"]["walked"][0]
    assert w.passed_waits() == [9, 12] and not w.melee_hits and n.get("chained", 0) >= 3, (w.passed, w.melee_hits, n)
    assert w2.melee_hits >= 3 and (not w2.passed[1:] or w2.passed[1][1] > w.passed[1][1] + 5.0), (w2.passed, w2.melee_hits)

    riding, walking = check_rider_range()
    return "volume 12 at %.0f s and no blow; without the rule: %d blows, %s; a rider fought from %s away, one on foot from " \
        "%.1f" % (w.passed[1][1], w2.melee_hits, "at %.0f s" % w2.passed[1][1] if w2.passed[1:] else "not in 300 s",
                  "%.1f" % max(riding) if riding else "-", max(walking))
