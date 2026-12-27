"""port/winplay/tests/test_way_rules.py checks how the player chooses and follows recorded ways.

Start with level_way_first for the choice between waits and level_reread for changes to the way file.
The onward checks follow one way into another. level_run and level_dash check speed and stops.
level_look_walk checks how the player steers between camera updates. level_other_way checks alternate routes.
level_carried follows a box on a moving object. level_go_back checks when a fall sends the player back
to a checkpoint."""

import math
import os
import struct
import tempfile

from winplay import carriers, geometry, image, player_report
from winplay.player import aim, doors, level, progress, way_files
from winplay.tests.support import HERE, check, put_back, scratch_folder
from winplay.tests.worlds import DeviceWorld, VolumeWorld
from winplay.tests.level_worlds import LevelWatcher, LevelWorld, SaveWorld, StandWorld, WallWorld, level_world_run
from winplay.tests.fight_worlds import FightWatcher, FightWorld, FireWorld, UnitWatcher, fire_world_run


@check
def level_way_first():
    """A wait the way file has a way for, with a place of the way near the unit, goes before another script's nearer wait
    that has none, and the answer says so once. The nearer wait goes first when only a way linked before the wait's own
    way is near the unit. Of two waits with ways, the one whose way leads to the other's goes first."""
    boxes = {9: ((2.5, -1.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff),
             12: ((-3.0, 4.0, 0.8), 0.0, (1.2, 1.2, 2.0), 0xffff)}
    ways = {"level": None, "start": (0.0, 0.0, 1.0, 0.0), "file": "first.txt", "holds": {}, "avoid": {},
            "stands": {}, "ways": {12: [[0.5, 0.5, 0.0], [-1.0, 2.0, 0.0], [-2.5, 3.5, 0.0]]}}
    w, a = level_world_run(200.0, boxes=boxes, waits=(12,), also=(42, 9), ways=ways)
    lv = a.level
    hops = [h["index"] for h in lv.hops]
    assert hops[:1] == [12] and [p[0] for p in w.passed] == [12], (hops, w.passed)
    assert lv.summary()["way first"] == [[40, 12]], lv.summary()["way first"]
    assert sum(1 for r in lv.rows if "goes first: the way file has a way to it near the unit" in r["what"]) == 1
    text = "\n".join(player_report.level_text(dict(lv.summary(), rows=lv.rows)))
    assert "script 40's wait for volume 12 went first" in text, text
    # only the wait's own way counts: way 5 leads into way 12, whose own places are all beyond WAY_JOIN
    linked = dict(ways, ways={5: [[0.5, 0.5, 0.0], [-1.5, 2.5, 0.0], [-2.2, 3.0, 0.0]],
                              12: [[-2.8, 3.6, 0.0], [-3.0, 4.0, 0.0]]})
    assert level.LevelAnswer.linked_way(12, linked)[1] == [12, 5]
    w3, a3 = level_world_run(60.0, boxes=boxes, waits=(12,), also=(42, 9), ways=linked)
    assert [h["index"] for h in a3.level.hops][:1] == [9] and a3.level.summary()["way first"] == [], (
        [h["index"] for h in a3.level.hops], a3.level.summary()["way first"])
    # Both waits with a way near, 12's leading to 9's: 12 first, though 9 is nearer
    led = dict(ways, ways={12: [[0.5, 0.5, 0.0], [-1.0, 2.0, 0.0], [-2.5, 3.5, 0.0]],
                           9: [[-2.5, 3.5, 0.0], [0.0, 1.5, 0.0], [2.5, -1.0, 0.0]]})
    assert level.LevelAnswer.linked_way(9, led)[1] == [9, 12]
    w4, a4 = level_world_run(200.0, boxes=boxes, waits=(12,), also=(42, 9), ways=led)
    assert [h["index"] for h in a4.level.hops][:2] == [12, 9] and [p[0] for p in w4.passed][:1] == [12], (
        [h["index"] for h in a4.level.hops], w4.passed)

    # The wait with a way near shows only once the other is gone for: that one is dropped
    class SlowScripts(LevelWorld):
        def threads(self):
            return [t for t in LevelWorld.threads(self) if t[1] != 42 or self.t >= 26.0]
    far = {9: ((14.0, -9.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff), 12: boxes[12]}
    go = lambda: level_world_run(90.0, boxes=far, waits=(9,), also=(42, 12), ways=ways, kind=SlowScripts)[1].level
    lv5 = go()
    assert [h["index"] for h in lv5.hops][:2] == [9, 12] and lv5.hops[0]["dropped"] <= 32.0 and \
        lv5.hops[1]["inside at"] is not None, lv5.hops
    with put_back():
        level.LevelAnswer.waits_by_way = lambda self, tests, second, r: []
        assert [h["index"] for h in go().hops] == [9]
    return "volume 12 by its way first (passed at %.0f s), the nearer volume 9 first without the rule, and " \
        "with only a way linked before it near; of two ways the one that leads to the other first" % w.passed[0][1]


@check
def level_reread():
    """A way file that changes during the run is read again before the next wait is gone for, and its new way walked; one
    that is no way file any more leaves the ways as they were."""
    boxes = {9: ((3.0, 2.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff), 12: ((0.0, 5.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff)}
    with scratch_folder(prefix="winplay-ways-") as folder:
        path = os.path.join(folder, "ways.txt")
        first, second = "start 0 0 0.9 0\nway 9  1.0 0.6 0.0  2.0 1.4 0.0\n", "way 12  2.4 2.6 0.0  1.2 3.8 0.0\n"

        def run_with(later):
            with open(path, "w", encoding="utf-8") as f:
                f.write(first)

            class NewsWorld(LevelWorld):
                told = False

                def read(self):
                    LevelWorld.read(self)
                    if self.passed and not self.told:
                        self.told = True
                        with open(path, "w", encoding="utf-8") as f:
                            f.write(later)
                        os.utime(path, ns=(1, 1))
            return level_world_run(limit=300.0, boxes=boxes, waits=(9, 12), kind=NewsWorld, ways=way_files.read_ways(path))
        w, a = run_with(first + second)
        s = a.level.summary()["way file"]
        assert [p[0] for p in w.passed] == [9, 12] and [n["volume"] for n in s["walked"]] == [9, 12] and \
            len(s["read again"]) == 1 and s["read again"][0][1] == [12], (w.passed, s)
        text = "\n".join(player_report.level_text(dict(a.level.summary(), rows=a.level.rows)))
        assert "read again at" in text and "(ways new or changed: 12)" in text, text
        w2, a2 = run_with("no way file\n")
        s2 = a2.level.summary()["way file"]
        assert [p[0] for p in w2.passed] == [9, 12] and not s2["read again"] and list(s2["ways"]) == ["9"] and \
            any("changed and is not used" in r["what"] for r in a2.level.rows), (w2.passed, s2)
    return "read again at %.0f s, the way to volume 12 walked from %.0f s; a spoilt file not used" % (
        s["read again"][0][0], s["walked"][1]["run second"])


class DoorWorld(StandWorld):
    """A StandWorld whose script may wait for a machine that moves only for a unit at the end of the way to volume 25."""

    def read(self):
        if self.waits and self.waits[0] == "machine":
            VolumeWorld.read(self)
            if geometry.flat(self.unit(), (5.0, 0.0)) <= 0.6:
                self.passed.append((self.waits.pop(0), round(self.t, 1)))
            return
        StandWorld.read(self)


ONWARD_BOXES = {9: ((1.0, 0.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff), 15: ((8.0, -3.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff)}
ONWARD_WAY = [[1.0, 0.0, 0.0], [2.0, -0.5, 0.0], [3.0, -0.5, 0.0], [4.0, 0.0, 0.0], [5.0, 0.0, 0.0]]
AT_ONCE = {9: (25, 0.0)}


def onward_run(onwards, waits=(9, "machine", 15), limit=120.0, kind=DoorWorld, boxes=ONWARD_BOXES, ways=None, goals=None, **kw):
    """A level of volume 9, a machine and volume 15, by a way file with ONWARDS and, unless WAYS says other, a way to 25: the
    world, the level answer, and how each way of the file that was walked ended, as (volume, end)."""
    file = {"level": None, "start": None, "file": "stand-in", "holds": {}, "avoid": {}, "onwards": onwards,
            "ways": ways or {25: ONWARD_WAY}}
    if goals is not None:
        file["goals"] = goals
    w, a = level_world_run(limit=limit, boxes=boxes, waits=waits, kind=kind, ways=file, **kw)
    return w, a.level, [(n["volume"], n["ended"]) for n in a.level.summary()["way file"]["walked"]]


def last_rows(lv, most=12):
    """What the level answer said last, for a check that fails."""
    return [r["what"] for r in lv.rows][-most:]


@check
def level_onward():
    """A way file's line "onward V W": a stand after V's wait that lasts walks the way to W, once; what the script waits for
    (here a machine that moves only for a unit at that way's end) comes, and the script's next wait is answered. Without the
    line the unit stands."""
    w, lv, ways = onward_run({9: (25, 40.0)}, limit=260.0)
    s = lv.summary()
    begun = [n["run second"] for n in s["way file"]["walked"] if n["volume"] == 25]
    assert [p[0] for p in w.passed] == [9, "machine", 15] and len(begun) == 1 and begun[0] >= w.passed[0][1] + 38.0 and \
        s["stands"][0].get("onward") == 25, (w.passed, ways, s["stands"], last_rows(lv))
    assert any("the way file's way to volume 25 is walked meanwhile" in r["what"] for r in lv.rows)
    w2, _, ways2 = onward_run({}, limit=260.0)
    assert [p[0] for p in w2.passed] == [9] and not ways2, (w2.passed, ways2)
    return "volume 9 at %.0f s, the way to 25 walked from %.0f s, volume 15 at %.0f s; without the line: stood" % (
        w.passed[0][1], begun[0], w.passed[2][1])


@check
def level_onward_at_once():
    """With 0 seconds the way on is begun in volume 9's box, not when its wait is seen gone, and is walked to its end though
    the script ends with that wait. If not begun in the box, it is begun when the wait is seen gone, once."""
    w, lv, _ = onward_run(AT_ONCE, limit=260.0)
    s = lv.summary()
    begun = [n["run second"] for n in s["way file"]["walked"] if n["volume"] == 25]
    assert [p[0] for p in w.passed] == [9, "machine", 15] and len(begun) == 1 and \
        begun[0] <= w.passed[0][1] + 3.0 < s["hops"][0]["passed at"] and s["hops"][0]["through"] == 25, (
            w.passed, begun, s["hops"][:2], last_rows(lv))
    w2, lv2, ways2 = onward_run(AT_ONCE, waits=(9,), also=None)
    with put_back():
        level.LevelAnswer.walk_through = lambda self, second, r: False
        w3, lv3, ways3 = onward_run(AT_ONCE, waits=(9,), also=None)
    for world, answer, ways in ((w2, lv2, ways2), (w3, lv3, ways3)):
        assert ways == [(25, "walked to its end")] and geometry.flat(world.unit(), (5.0, 0.0)) <= 0.8, (
            ways, world.unit(), last_rows(answer))
    assert any("before the unit was seen in its box" in r["what"] for r in lv3.rows), last_rows(lv3)
    return "volume 9 at %.0f s, the way on from %.0f s" % (w.passed[0][1], begun[0])


@check
def level_onward_gone_back():
    """A wait that has not passed by the end of its way on is gone for again, and then stood for."""
    class SlowWorld(DoorWorld):
        """Volume 9's wait passes only for a unit 8 s in its box."""
        inside_for = 0.0

        def read(self):
            if self.waits and self.waits[0] == 9:
                VolumeWorld.read(self)
                self.inside_for = self.inside_for + self.FRAME if self.inside_box(9) else 0.0
                if self.inside_for >= 8.0:
                    self.passed.append((self.waits.pop(0), round(self.t, 1)))
                return
            DoorWorld.read(self)
    w, lv, _ = onward_run(AT_ONCE, limit=400.0, kind=SlowWorld)
    gone = [r["run second"] for r in lv.rows if "way on to volume 25 is walked at once" in r["what"]]
    assert [p[0] for p in w.passed][:1] == [9] and len(gone) == 1 and w.passed[0][1] > gone[0] + 10.0, (
        w.passed, gone, last_rows(lv))
    return "volume 9 at %.0f s" % w.passed[0][1]


@check
def level_onward_from_save():
    """From a save that lies past volume 9's wait, no script waiting for anything: on a level with goals the way on beside the
    unit is joined, once, also by a unit on the first place of the way before it with the way on too low to count as
    near. With no goals the unit stands."""
    from_save = dict(limit=60.0, waits=(), also=None, start=(1.0, 0.0, 1.6))
    w, lv, ways = onward_run(AT_ONCE, goals=[[9], [25]], **from_save)
    assert ways == [(25, "walked to its end")] and geometry.flat(w.unit(), (5.0, 0.0)) <= 0.8, (ways, w.unit(), last_rows(lv))
    w2, lv2, ways2 = onward_run(AT_ONCE, goals=[], **from_save)
    assert not ways2 and geometry.flat(w2.unit(), (5.0, 0.0)) > 0.8, (ways2, w2.unit(), last_rows(lv2))
    low = {9: [[0.0, 0.0, 0.0], [1.0, 0.0, 0.0]], 25: [[1.2, 0.0, -0.7]] + [[x, y, -0.7] for x, y, _ in ONWARD_WAY[1:]]}
    w3, lv3, ways3 = onward_run(AT_ONCE, goals=[[9], [25]], ways=low, **from_save)
    assert geometry.flat(w3.unit(), (6.0, 0.0)) <= 0.8, (       # (the frame is the unit's own first place there)
        ways3, w3.unit(), last_rows(lv3))


@check
def level_onward_chain():
    """One way on leads into the next when that volume has such a line too. Past the end of such a chain the stand for the
    first script, whose machine never moves, ends once the unit is beside the way to the other script's volume."""
    chain, links = {25: ONWARD_WAY[:3], 26: ONWARD_WAY[3:]}, {9: (25, 0.0), 25: (26, 0.0)}
    w, lv, ways = onward_run(links, waits=(9,), also=None, ways=chain)
    assert ways == [(25, "walked to its end"), (26, "walked to its end")] and \
        geometry.flat(w.unit(), (5.0, 0.0)) <= 0.8, (ways, w.unit(), last_rows(lv))

    class StuckWorld(StandWorld):
        def read(self):
            if self.waits and self.waits[0] == "machine":
                VolumeWorld.read(self)
                return
            StandWorld.read(self)

        def threads(self):
            other = (0x002a0002, 42, 33, ("call", 33, None, [("value", 5, 15), ("call", 28, None, [])]), 0, [33, 21, 0])
            return [other] + StandWorld.threads(self)
    stuck = dict(limit=160.0, waits=(9, "machine"), kind=StuckWorld, ways={**chain, 15: [[5.5, -0.5, 0.0], [8.0, -3.0, 0.0]]})
    _, lv2, _ = onward_run(links, **stuck)
    assert [h["index"] for h in lv2.hops][:2] == [9, 15] and lv2.hops[1]["inside at"] is not None and any(
        "the way on led past that wait to volume 26" in r["what"] for r in lv2.rows), (lv2.hops, last_rows(lv2))
    with put_back():
        level.LevelAnswer.waits_by_way = lambda self, tests, second, r: []
        _, lv3, ways3 = onward_run(links, **stuck)
    # it stands at the chain's end, the first way on not walked a second time
    assert [h["index"] for h in lv3.hops] == [9] and [volume for volume, _ in ways3] == [25, 26], (lv3.hops, last_rows(lv3))


@check
def level_onward_moving_floor():
    """Volume 9's box is on a floor that goes 2.0 down and up again in 30 s, low as the unit comes onto it, with a wall at its
    end until it is up: the way on is joined there and walked off it."""
    class ArmWorld(DoorWorld):
        came = None

        def settle(self):
            x = self.eye[0]
            if not 0.6 <= x <= 4.5:
                self.eye[2] = 1.6
                return
            self.came = self.t if self.came is None else self.came
            down = 1.0 + math.cos(2.0 * math.pi * (self.t - self.came) / 30.0)
            self.eye[2] = 1.6 - down
            if down > 0.5:
                self.eye[0] = min(x, 4.3)
    high = {**ONWARD_BOXES, 9: ((1.0, 0.0, -0.4), 0.0, (1.0, 1.0, 5.0), 0xffff)}
    w, lv, _ = onward_run(AT_ONCE, limit=200.0, boxes=high, kind=ArmWorld)
    assert [p[0] for p in w.passed] == [9, "machine", 15] and \
        any("a floor that moves, joined by its flat distance" in r["what"] for r in lv.rows), (
            w.passed, w.unit(), last_rows(lv, 16))


@check
def level_onward_in_a_fight():
    """Check that the player notices the end of volume 9's wait during a fight on the way to volume 12.
    Reads of the script count even while the player pushes the stick. The player must notice within
    12 seconds and answer the wait at volume 12."""
    ways = {"level": None, "start": None, "file": "stand-in", "holds": {}, "avoid": {}, "onwards": {9: (12, 0.0)}, "runs": {12},
            "ways": {12: [[3.0, 2.0, 0.0], [1.0, 2.5, 0.0], [-1.0, 3.5, 0.0], [-3.0, 4.5, 0.0], [-5.0, 5.5, 0.0],
                          [-6.0, 6.0, 0.0]]}}
    w, lv = fire_world_run(watcher=FightWatcher, kind=FightWorld, foe_until=1e9, fight=True, foe=(3.0, 5.2, 1.0), ways=ways)
    assert [p[0] for p in w.passed] == [9, 12] and [h["index"] for h in lv.hops] == [9, 12] and \
        lv.hops[0]["passed at"] <= w.passed[0][1] + 12.0 and w.deaths == 0, (w.passed, lv.hops)


@check
def level_run():
    """A way that is run (a way file's run line): its pushes go on over several places, no fight and no retreat begins on it
    though enemies are near and the unit is hit, all but at most the last place are reached and the unit is there sooner
    than by the same way walked. It begins with a full shield."""
    way = lambda runs: {"level": None, "start": None, "file": "stand-in", "holds": {}, "avoid": {}, "runs": runs,
                        "ways": {12: [[2.4, 2.6, 0.0], [1.8, 3.4, 0.0], [1.0, 4.0, 0.0], [0.0, 4.6, 0.0],
                                      [-1.0, 5.2, 0.0],
                                      [-2.0, 5.2, 0.0], [-3.0, 5.4, 0.0], [-4.5, 5.6, 0.0], [-6.0, 6.0, 0.0]]}}
    go = lambda runs, **kw: fire_world_run(watcher=FightWatcher, kind=FightWorld, foe_until=1e9, wall=True, fight=True,
                                           shield=0.05, body=0.01, ways=way(runs), walk=0.15, **kw)
    w, lv = go({12})
    s = lv.summary()
    n = s["way file"]["walked"][0]
    assert [p[0] for p in w.passed] == [9, 12] and n.get("chained", 0) >= 3 and n.get("run from") and \
        n["reached"] >= n["places"] - 1, (w.passed, n)
    while_run = [f for f in s["vitality"]["fights"] if n["run from"][0] <= f["run second"] <= (n["to"] or 1e9)]
    assert not while_run and not s["vitality"]["retreats"] and w.lowest > 0.0 and w.deaths == 0, (while_run, w.lowest)
    text = "\n".join(player_report.level_text(dict(s, rows=lv.rows)))
    assert "run to 12" in text and "in one push" in text and "the way is run from place" in text, text
    w2, lv2 = go(set())
    n2 = lv2.summary()["way file"]["walked"][0]
    assert not n2.get("chained") and (not w2.passed[1:] or w.passed[1][1] < w2.passed[1][1] - 5.0), (
        w.passed, w2.passed)
    # a place out of sight beside it: gone to with the shield low, the enemy near fought from there, and the way run on once the shield is whole
    cover = dict(way({12}), covers=[{"volume": 12, "box": [-1.5, 1.4, 3.0, 6.0], "places": [[0.6, 3.6, 0.0], [1.4, 2.8, 0.0]]}])
    w3, lv3 = fire_world_run(watcher=FightWatcher, kind=FightWorld, foe_until=1e9, fight=True, shield=0.2, body=0.002,
                             foe_shield=0.0, ways=cover, walk=0.15)
    s3 = lv3.summary()["vitality"]
    r3 = [x for x in s3["retreats"] if x.get("cover") == 12]
    assert r3 and [p[0] for p in w3.passed] == [9, 12] and w3.deaths == 0 and any(
        r3[0]["run second"] <= f["run second"] <= (r3[0]["to"] or 1e9) for f in s3["fights"]), (
        s3["retreats"], s3["fights"], w3.passed, w3.deaths)
    return "volume 12 at %.0f s in %d pushes (%d places taken in the same push as the one before), walked: %s in %d; a place " \
        "out of sight gone to at %.0f s, the way run on at %.0f s" % (
            w.passed[1][1], n["pushes"], n["chained"], "%.0f s" % w2.passed[1][1] if w2.passed[1:] else "not in 300 s",
            n2["pushes"], r3[0]["run second"], r3[0]["to"])


@check
def level_dash():
    """A way file's dash line: a run way whose move stick stays over from one push to the next. All but at most the last
    place are reached, the unit is there sooner than by the same way only run, the stick is let go at the way's end,
    and no size of a step is learned from a push that keeps the stick over."""
    places = [[2.4, 2.6, 0.0], [1.8, 3.4, 0.0], [1.0, 4.0, 0.0], [0.0, 4.6, 0.0], [-1.0, 5.2, 0.0], [-2.0, 5.2, 0.0],
              [-3.0, 5.4, 0.0], [-4.5, 5.6, 0.0], [-6.0, 6.0, 0.0], [-7.5, 6.6, 0.0], [-9.0, 7.6, 0.0],
              [-10.4, 8.8, 0.0], [-11.6, 10.2, 0.0], [-12.6, 11.8, 0.0]]
    boxes = {9: ((3.0, 2.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff), 12: ((-12.6, 11.8, 0.8), 30.0, (1.2, 0.8, 2.0), 0xffff)}
    way = lambda dash: {"level": None, "start": None, "file": "stand-in", "holds": {}, "avoid": {}, "runs": {12},
                        "dashes": {12} if dash else set(), "ways": {12: places}}
    go = lambda dash: fire_world_run(boxes=boxes, watcher=FightWatcher, kind=FightWorld, foe_until=0.0, fight=True, walk=0.15,
                                     ways=way(dash))
    (w, lv), (w2, lv2) = go(True), go(False)
    s, n, n2 = lv.summary(), lv.summary()["way file"]["walked"][0], lv2.summary()["way file"]["walked"][0]
    assert [p[0] for p in w.passed] == [9, 12] == [p[0] for p in w2.passed], (w.passed, w2.passed, n, n2)
    spent = lambda q: q["to"] - q["run from"][0]
    assert n.get("dashed", 0) >= 3 and not n2.get("dashed") and n["reached"] >= n["places"] - 1 and \
        spent(n) < spent(n2) - 1.0, (n, n2)
    assert not lv.left_on and w.sticks["left"] == (0.0, 0.0), w.sticks
    assert s["way file"]["dashes"] == [12] and "dash to 12" in "\n".join(player_report.level_text(dict(s, rows=lv.rows)))
    folder = os.path.join(HERE, "..", "..", "build", "winplay")
    os.makedirs(folder, exist_ok=True)
    with tempfile.NamedTemporaryFile("w", dir=folder, suffix=".txt") as f:
        f.write("way 12: 1 2 0, 2 3 0\ndash 12\nrest 12 2 3 0\nway 9: 0 0 0, 1 1 0\nrun 9\n")
        f.flush()
        got = way_files.read_ways(f.name)
    assert got["dashes"] == {12} and got["runs"] == {9, 12} and got["rests"] == {12: [[2.0, 3.0, 0.0]]}, got
    # a place to rest at (its rest line): hit on the way there, the unit stands at it with the stick let go until its
    # shield is whole, and dashes on
    w3, lv3 = fire_world_run(boxes=boxes, watcher=FightWatcher, kind=FightWorld, foe_until=1e9, wall=True, fight=True,
                             walk=0.15, foe=(-3.0, 7.4, 1.0), reach=6.4, shield=0.4, body=0.02,
                             ways=dict(way(True), rests={12: [[-10.4, 8.8, 0.0]]}))
    n3 = lv3.summary()["way file"]["walked"][0]
    assert [p[0] for p in w3.passed] == [9, 12] and w3.deaths == 0 and len(n3.get("rested") or []) == 1 and \
        n3["rested"][0][1] - n3["rested"][0][0] > 1.0 and n3["rested"][0][2] == 12 and n3["dashed"] >= 3, (w3.passed, n3)
    text = "\n".join(player_report.level_text(dict(lv3.summary(), rows=lv3.rows)))
    assert "a rest at place 12 of the way" in text and "rests on the way to 12" in text, text
    # struck where it rests, it goes on at once, not after RUN_REST seconds of it
    w4, lv4 = fire_world_run(boxes=boxes, watcher=FightWatcher, kind=FightWorld, foe_until=1e9, wall=True, fight=False, retreat=False,
                             walk=0.15, foe=(-3.0, 7.4, 1.0), reach=8.2, shield=0.09, body=0.02,
                             ways=dict(way(True), rests={12: [[-10.4, 8.8, 0.0]]}))
    n4 = lv4.summary()["way file"]["walked"][0]
    assert [p[0] for p in w4.passed] == [9, 12] and n4.get("struck at rest") == 1 and len(n4["rested"]) == 1 and \
        n4["rested"][0][1] - n4["rested"][0][0] < 4.0, (w4.passed, n4)
    return "%d places in %.1f s with the stick kept over (%d pushes), %.1f s only run (%d pushes); a rest of %.1f s, one of %.1f s " \
        "where the unit was struck" % (n["places"], spent(n), n["pushes"], spent(n2), n2["pushes"], n3["rested"][0][1] - n3["rested"][0][0],
                                       n4["rested"][0][1] - n4["rested"][0][0])


class LateWorld(LevelWorld):
    """LevelWorld whose camera is a picture's, one each LATE seconds; at TURNED seconds the view is turned by 90 degrees between
    two. RECORD: whether the look's own record can be read."""
    late, record = 0.8, True
    picture, turned = None, 31.0

    def read(self):
        LevelWorld.read(self)
        if self.turned is not None and self.t >= self.turned:
            self.turned, self.yaw = None, geometry.off(0.0, self.yaw + 90.0)
        if self.picture is None or self.t - self.picture[0] >= self.late - 1e-6:
            self.picture = (self.t, LevelWorld.values(self)[:2])

    def values(self):
        got = list(LevelWorld.values(self))
        got[0], got[1] = [list(q) for q in self.picture[1]]
        return got


def with_look_record(watcher):
    """The WATCHER class with the look's record, by its world's view, where the world has one."""
    class Looks(watcher):
        def value(self, spec):
            if spec[0] == aim.LOOK_VIEW:
                return [math.radians(self.world.yaw), math.radians(self.world.pitch)] if self.world.record else None
            return watcher.value(self, spec)
    return Looks


@check
def level_look_walk():
    """A walk steered by the look's own record. Where a picture comes only each 0.8 s, a push is judged soon after it ends,
    with the camera still behind, and a view turned since the last picture does not send the unit the wrong way.
    Without the record the walk goes by the camera."""
    boxes = {9: ((9.0, 2.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff), 12: ((-6.0, 6.0, 0.8), 30.0, (1.2, 0.8, 2.0), 0xffff)}

    def go(record=True):
        world = type("Late", (LateWorld,), {"record": record, "watcher_class": with_look_record(LevelWatcher)})
        with put_back(DeviceWorld):
            DeviceWorld.FRAME = 0.1
            w, a = level_world_run(kind=world, boxes=boxes, limit=400.0, walk=0.2)
        assert [p[0] for p in w.passed] == [9, 12] and a.level.by_look == record, (w.passed, record)
        return w.passed[1][1] - 20.0
    by_look, by_camera = go(), go(record=False)
    assert by_look < 0.85 * by_camera, (by_look, by_camera)
    turned = geometry.turned_to([0.6, 0.0, 0.8], 90.0)
    assert turned[2] == 0.8 and abs(turned[1] - 0.6) < 1e-9, turned
    return "both volumes in %.0f s by the look, %.0f s by the camera, a picture each 0.8 s" % (by_look, by_camera)


@check
def level_look_far():
    """With the look's record and no enemy near, a push goes over several places of a way, though it is not one that is run.
    No such walking push does on a planned stretch: that goes close by edges, and a push ends where the load lets it."""
    begin = level.LevelAnswer.begin_way

    def go(record):
        world = type("LateFire", (FireWorld,), {"record": record})
        w, lv = fire_world_run(watcher=with_look_record(UnitWatcher), kind=world, foe_until=0.0, walk=0.2,
                               ways={"level": None, "start": (0.0, 0.0, 1.0, 0.0), "file": "stand-in", "holds": {},
                                     "avoid": {}, "ways": {12: [[3.0 - k, 2.0 + 0.5 * k, 0.0] for k in range(1, 9)]}})
        assert [p[0] for p in w.passed] == [9, 12], w.passed
        return w.passed[1][1], sum(1 for r in lv.rows if "in one push" in r["what"])

    def planned(self, *args, **kw):
        begin(self, *args, **kw)
        if self.kept is not None:
            self.kept["planned"] = True
    (at, chained), (without, none) = go(True), go(False)
    assert chained and not none and at < without, (at, chained, without, none)
    with put_back():
        level.LevelAnswer.begin_way = planned
        assert go(True)[1] == 0
    return "%d pushes over several places, %.0f s sooner" % (chained, without - at)


@check
def level_other_way():
    """A way file's "or" line lets the unit take another way to the volume when the first way's door stays shut.
    Without the line the unit does not get there."""
    boxes = {9: ((7.0, 0.0, 0.8), 0.0, (0.8, 1.0, 1.0), 0xffff)}
    ways = {"ways": {9: [[1.0, 0.0, 0.0], [2.2, 0.0, 0.0], [3.5, 0.0, 0.0], [5.2, 0.0, 0.0], [7.0, 0.0, 0.0]]},
            "holds": {}, "avoid": {}, "level": None, "start": None, "file": "a way"}
    worlds, flags = [], {}
    other = [[2.2, 0.0, 0.0], [2.4, -3.0, 0.0], [5.5, -3.0, 0.0], [6.0, -1.0, 0.0], [7.0, 0.0, 0.0]]

    def read_doors(self, second):
        u = worlds[-1].unit()
        self.doors_near = {5: {"index": 5, "second": second, "centre": [4.0, 0.0, u[2] + 0.3], "away": geometry.flat(u, (4.0, 0.0)),
                               "radius": 1.5, "open": 0.0, "state": "shut", "flags": 0, "front": True, "others": 0}}
        self.door_states = {5: "shut"}
        if flags:
            self.door_states[6] = "shut"
            self.door_places = {5: [4.0, 0.0, u[2] + 0.3], 6: [4.0, -3.0, u[2] + 0.3]}
            self.door_held = dict((idx, bool(f & doors.DOOR_NOT_ITSELF)) for idx, f in flags.items())
        return self.doors_near

    class World(WallWorld):
        def __init__(self, *args, **kw):
            worlds.append(self)
            WallWorld.__init__(self, *args, **kw)
    got = []
    with put_back():
        level.LevelAnswer.read_doors = read_doors
        for more in ({"ors": {9: [list(other)]}}, {}):
            got.append(level_world_run(limit=240.0, boxes=boxes, waits=(9,), kind=World, cell=0, fine=0, walls=(
                ((4.0, -1.5), (4.0, 30.0)),), ways=dict(ways, ways={9: list(ways["ways"][9])}, **more)))
    (w, a), (x, b) = got
    s = a.level.summary()
    assert [q[0] for q in w.passed] == [9] and s["other ways"] == {"9": 1}, (w.passed, s["other ways"], [q["what"] for q in a.level.rows][-12:])
    assert "The way to volume 9 was changed for another of the file's at a shut door, 1 time" in "\n".join(
        player_report.level_text(dict(s, rows=a.level.rows)))
    assert not x.passed, x.passed
    # a door that opens for nobody who comes near: the other way from the start, with no stand at it
    flags.update({5: doors.DOOR_NOT_ITSELF, 6: 0})
    with put_back():
        level.LevelAnswer.read_doors = read_doors
        for both in (0, doors.DOOR_NOT_ITSELF):
            flags[6] = both
            got.append(level_world_run(limit=240.0, boxes=boxes, waits=(9,), kind=World, cell=0, fine=0, walls=(
                ((4.0, -1.5), (4.0, 30.0)),), ways=dict(ways, ways={9: list(ways["ways"][9])}, ors={
                    # (it begins past the first way's door, for a unit that turns back from there)
                    9: [[[5.2, 0.0, 0.0], [3.5, 0.0, 0.0]] + other]})))
    (y, c), (z, d) = got[2:]
    assert [q[0] for q in y.passed] == [9] and y.passed[0][1] < w.passed[0][1] - 20.0 and not c.level.other_ways and any(
        "does not open by itself: another of the file's ways" in q["what"] for q in c.level.rows), (
            y.passed, w.passed, [q["what"] for q in c.level.rows][-12:])
    assert not any("does not open by itself" in q["what"] for q in d.level.rows)
    return "passed at %.0f s by the other way, at %.0f s where the first way's door opens for nobody; without the line not in " \
        "240 s" % (w.passed[0][1], y.passed[0][1])


class CarrierWatcher(LevelWatcher):
    """Volume 9's box in the frame of node 1 of object 7, which the level names 102."""
    base = image.IMAGE_BASE
    NAMES, TAGS, SCENARIO, VOLUMES = 0x10000, 0x20000, 0x30000, 0x40000
    MODEL, NODES, THING, DEFINITION = 0x50000, 0x60000, 0x70000, 0x80000

    def __init__(self, world):
        LevelWatcher.__init__(self, world)
        self.addresses = {"g_object_indices_by_name": 0x1000, "g_tag_instances": 0x1004, "g_scenario": 0x1008}

    def object_address(self, handle):
        return self.THING if handle & 0xffff == 7 else None

    def read_at(self, address, size):
        w = self.world
        known = {0x1000: ("<I", self.NAMES), 0x1004: ("<I", self.TAGS), 0x1008: ("<I", self.SCENARIO),
                 self.SCENARIO + 0x10c: ("<I", self.VOLUMES), self.VOLUMES + 0x44 * 9 + 8: ("<i", 0x1234),
                 self.NAMES + 4 * 102: ("<i", 0x120007), self.NAMES + 4 * 103: ("<i", -1),
                 self.THING: ("<I", 0xe1230005), self.THING + 0x116: ("<h", 0x200),
                 self.TAGS + 16 * 5 + 8: ("<I", self.DEFINITION), self.DEFINITION + 0x38: ("<i", 0x770006),
                 self.TAGS + 16 * 6 + 8: ("<I", self.MODEL), self.MODEL + 0x78: ("<i", 2), self.MODEL + 0x7c: ("<I", self.NODES),
                 self.NODES: ("<i", 0x99), self.NODES + 0x5c: ("<i", 0x1234)}
        if address in known:
            raw = struct.pack(*known[address])
            return raw if len(raw) == size else None
        if address == self.THING + 0x200 + 0x34 and size == 0x34:
            # half the size again, turned a quarter to the left
            return struct.pack("<13f", 1.5, 0, 1, 0, -1, 0, 0, 0, 0, 1, *w.carrier())
        return None


class CarrierWorld(LevelWorld):
    """The object goes along x, stands from 40 to 55 s, goes on, and stands for good from 70 s."""
    watcher_class = CarrierWatcher

    def carrier(self):
        t = self.t
        return [52.0 - min(t, 40.0) - (0.6 * (min(t, 70.0) - 55.0) if t > 55.0 else 0.0), 1.0, 0.0]

    def inside_box(self, k):
        if k != 9:
            return LevelWorld.inside_box(self, k)
        x, y, _ = self.carrier()
        u = self.unit()
        return abs(u[0] - x - 0.25) < 0.5 and abs(u[1] - y + 0.25) < 0.5


@check
def level_carried():
    """A box placed on an object is where the object's node has it now, as the game works it out. The walk to it begins
    when it stands and ends when it moves far enough off. One whose object is not in the level is left alone."""
    # its middle 0.25 to each side of the node (the game scales the box's place, not its extents)
    carried = {9: ((0.0, 0.0, 0.5), 0.0, (1.0, 1.0, 2.0), 102), 12: ((-2.0, 4.0, 0.8), 30.0, (1.2, 0.8, 2.0), 0xffff)}
    w, a = level_world_run(kind=CarrierWorld, boxes=carried, waits=(9, 12), limit=260.0)
    gone, b = level_world_run(kind=CarrierWorld, boxes={9: carried[9][:3] + (103,), 12: carried[12]}, waits=(9, 12),
                              limit=80.0)
    told = [r["what"] for r in a.level.rows]
    first = [r for r in a.level.rows if "is carried by object 7" in r["what"]]
    assert [r["what"].endswith("it stands") for r in first][:4] == [False, True, False, True], [r["what"] for r in first]
    assert [t for t in told if "moved off with object 7: the walk to it ends" in t], told[:60]
    assert [k for k, _ in w.passed] == [9, 12] and w.passed[0][1] > 70.0, w.passed
    alone = [r["what"] for r in b.level.rows if "placed on an object (its object name 103): left alone" in r["what"]]
    assert alone and not gone.passed, (alone, gone.passed)
    box = carriers.carried_box(CarrierWatcher(w), 9, {"volume object": 102, "volume position": [1.0, 0.0, 0.0],
                                                 "volume forward": [1.0, 0.0, 0.0], "volume up": [0.0, 0.0, 1.0]})
    at = w.carrier()
    assert [round(c, 4) for c in box["volume position"]] == [round(at[0], 4), round(at[1] + 1.5, 4), 0.0] and \
        box["volume forward"] == [0.0, 1.0, 0.0] and box["volume up"] == [0.0, 0.0, 1.0] and \
        box["carried by"] == 7, box
    return "stood from %.0f, moved off, stood again; passed at %.0f s; one with no object left alone" % (
        [r["run second"] for r in first if r["what"].endswith("it stands")][0], w.passed[0][1])


class PitWorld(SaveWorld):
    """SaveWorld with a pit across the way from 9 to 12: the unit falls into it at most FALLS times, DEEP, and only the checkpoint,
    where 9 was passed, gets it out."""
    falls, deep, fell, save = 1, 9.0, 0, None

    def read(self):
        was = list(self.eye)
        left = self.left_at is not None
        SaveWorld.read(self)
        if self.passed and self.save is None:
            self.save = list(self.eye), self.game_time()
        if left and self.left_at is None:
            self.eye, self.base = list(self.save[0]), self.t - self.save[1] / 30.0
        elif self.pit(was):
            if not self.pit(self.eye):
                self.eye = was
        elif self.fell < self.falls and self.passed and geometry.flat(self.eye, (0.0, 4.0)) <= 0.8:
            self.fell += 1
            self.eye[2] -= self.deep

    def pit(self, q):
        return q[2] < 0.0 and geometry.flat(q, (0.0, 4.0)) <= 1.2


def pit_run(limit=400.0, on=True, **pit):
    """A walk over the pit: (the world, the level answer, the notes of returns to the checkpoint, the volumes asked to save).
    ON: whether it may go back at all."""
    copies, begin = [], level.LevelAnswer.__init__

    def noted(self, *a, **k):
        begin(self, *a, **k)
        self.stuck_on, self.keep_saves = on, lambda v: copies.append(v) or ("stand-in", 1)
    with put_back():
        level.LevelAnswer.__init__ = noted
        w, a = level_world_run(limit=limit, kind=type("OnePit", (PitWorld,), pit), cell=0.0, ways={
            "level": None, "start": (0.0, 0.0, 1.0, 0.0), "file": "stand-in", "holds": {}, "avoid": {},
            "ways": {12: [[2.0, 3.0, 0.0], [1.0, 3.5, 0.0], [0.0, 4.0, 0.0], [-1.0, 4.0, 0.0], [-2.0, 4.0, 0.0]]}},
            boxes={9: ((3.0, 2.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff),
                   12: ((-2.0, 4.0, 0.8), 30.0, (1.2, 0.8, 2.0), 0xffff)})
    return w, a.level, [n for n in a.level.summary()["saves"] if n.get("back")], copies


@check
def level_go_back():
    """A unit that fell off a way to a floor no way leads up from, or that does not get on, goes back to the level's own
    checkpoint by the game's save and quit, counted in the report with no set back and no copy; three times in a row from one
    checkpoint at most; not without the rule."""
    w, lv, back, copies = pit_run()
    s = lv.summary()
    assert w.fell == 1 and w.passed[-1][0] == 12 and len(back) == 1 and "dropped" in back[0]["back"] and \
        not s["set back"] and not copies and back[0]["kept as"] is None, (w.fell, w.passed, back, s["set back"], copies)
    text = "\n".join(player_report.level_text(dict(s, rows=lv.rows)))
    assert "back to the level's own checkpoint, stuck: 1 time" in text and "no way leads up again" in text, text
    # a hole that is too shallow for a fall and is left by nothing but the checkpoint: the clock finds it
    held, _, late, _ = pit_run(deep=1.7, limit=600.0)
    assert held.passed[-1][0] == 12 and len(late) == 1 and "did not get on" in late[0]["back"], (held.passed, late)
    again, _, times, _ = pit_run(falls=99, limit=700.0)
    assert len(times) == progress.STUCK_BACKS and again.fell >= progress.STUCK_BACKS and \
        [p[0] for p in again.passed] == [9], (times, again.fell, again.passed)
    off, lv, _, _ = pit_run(on=False)
    assert not lv.summary()["saves"] and [p[0] for p in off.passed] == [9], off.passed
    return "fell at %.0f s, on again at %.0f s, 12 passed at %.0f s; a hole found by the clock at %.0f s; %d times at most" % (
        back[0]["run second"], back[0]["went on at"], w.passed[-1][1], late[0]["run second"], progress.STUCK_BACKS)


@check
def level_fall_forgotten():
    """Check that the player forgets a fall if another wait passes after it.
    Such a drop leads onward on the third level's last way. While the player stands after a wait passes,
    a new fall can still send the player back to the checkpoint. Time alone cannot."""
    _, lv, _, _ = pit_run()
    fell, below, above = {"second": 0.0, "height": 9.0, "volume": 12}, [0.0, 0.0, 0.0], [0.0, 0.0, 9.0]
    lv.stuck_on, lv.saving, lv.stuck_tries, lv.kept, lv.planned, lv.gain_at = True, None, 0, None, None, 100.0
    lv.hop, lv.dropped = lv.hop or {}, dict(fell, passed=len(lv.passed))
    assert "dropped 9.0" in lv.stuck({"unit centre": below}, 100.0)
    lv.dropped = dict(fell, passed=len(lv.passed) - 1)
    assert lv.stuck({"unit centre": below}, 100.0) is None and lv.dropped is None, lv.dropped
    lv.hop, lv.stand_for, lv.dropped = None, [40, 90.0], dict(fell, passed=len(lv.passed))
    assert "dropped 9.0" in lv.stuck({"unit centre": below}, 100.0)
    lv.dropped = None
    assert lv.stuck({"unit centre": above}, 1000.0) is None
    return "a drop that led on forgotten, one in a stand gone back for"
