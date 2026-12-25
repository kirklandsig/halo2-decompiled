"""port/winplay/tests/test_way_crossings.py: what a way of a way file crosses: ledges and gaps jumped over, loose things on the
floor, and holes in it."""

import os

from winplay import geometry
from winplay.player import common, way_files, way_walk
from winplay.tests.support import change, check, put_back, scratch_folder
from winplay.tests.level_worlds import BackWorld, WallWorld, level_world_run


class LedgeWorld(WallWorld):
    """WallWorld with a landing HIGH above the floor from x EDGE on:
     its face stops the player, but for the push of a crouched jump
    that began within CLOSE of x FROM. A walk back over the edge falls."""

    def __init__(self, start, boxes, waits, scene_end=20.0, also=None, edge=3.1, frm=2.65, close=0.2, high=1.0, **world):
        self.edge, self.frm, self.close, self.high = edge, frm, close, high
        self.leaps, self.good, self.landed = [], set(), None
        WallWorld.__init__(self, start, boxes, waits, scene_end, also, walls=(((edge, -30.0), (edge, 30.0)),), **world)
        self.base = self.eye[2]

    def play(self, now, steps):
        names = [s[2][0] for s in steps if s[1] == "press"]
        if "a-button" in names:
            self.leaps.append(round(self.unit()[0], 2))
            if "left-thumb" in names and abs(self.unit()[0] - self.frm) <= self.close:
                self.good.update(s[0] for s in steps)
        return WallWorld.play(self, now, steps)

    def settle(self):
        keep, up = self.walls, self.eye[2] > self.base + 0.5
        if up or self.held and self.held_line in self.good:
            self.walls = []
        WallWorld.settle(self)
        self.walls = keep
        self.eye[2] = self.base + (self.high if self.eye[0] > self.edge else 0.0)
        if self.landed is None and self.eye[0] > self.edge:
            self.landed = self.t


@check
def level_leap():
    """The run-up of a jumped leg: a landing 1.0 up that only a crouched jump begun within 0.2 of one place reaches. The
    place before a `jump` line's is come to by short pushes until the unit is as far from the landing as it is, 0.15 less or
    0.1 more, the jump is made from there, and one that was not up is made again from there and not from the landing's foot;
    the wait on the landing passes. With the run-up's place 0.45 too near, every jump fails: the tries are counted, and the
    way is left."""
    boxes = {9: ((7.0, 0.0, 1.8), 0.0, (0.8, 1.0, 1.0), 0xffff)}
    got = {}
    for name, frm, close in (("right", 2.65, 0.2), ("narrow", 2.65, 0.08), ("wrong", 2.2, 0.2)):
        ways = {"ways": {9: [[1.0, 0.0, 0.0], [2.65, 0.0, 0.0], [3.4, 0.0, 1.0], [7.0, 0.0, 1.0]]}, "holds": {},
                "avoid": {}, "level": None, "start": None, "file": "a way", "jumps": {9: [[3.4, 0.0, 1.0]]}, "runs": [9]}
        w, a = level_world_run(limit=160.0, boxes=boxes, waits=(9,), kind=LedgeWorld, ways=ways, frm=frm, close=close)
        got[name] = (w, a, a.level.summary()["way file"]["walked"][0])
    w, a, n = got["right"]
    assert w.passed and w.landed and w.landed < 60.0 and all(abs(x - 2.65) <= 0.2 for x in w.leaps) and \
        n["jumps"] == len(w.leaps) <= 3 and n["backs"] == 0, (w.passed, w.landed, w.leaps, n)
    w, a, n = got["narrow"]
    assert n["jumps"] >= 1 and all(abs(x - 2.65) <= 0.2 for x in w.leaps[:way_walk.WAY_LEAPS]) and \
        (w.landed is not None or n.get("leaps again", 0) >= 3), (w.passed, w.landed, w.leaps, n)
    w, a, n = got["wrong"]
    rows = [r["what"] for r in a.level.rows]
    assert not w.passed and n.get("leaps again") == way_walk.WAY_LEAPS and n["ended"] and \
        any("was not up" in r and "again from place 2" in r for r in rows), (w.leaps, n, rows[-6:])
    return "up at %.1f s from %s; %d tries again from a run-up too near" % (
        got["right"][0].landed, got["right"][0].leaps, n["leaps again"])


class GapWorld(WallWorld):
    """WallWorld with a gap in the floor from x 3.0 to 3.9: it is crossed only by a jump begun from 2.4 to 3.0 with at least
    0.3 run before it in the same push, and not crouched; any other walk into it falls 3. The landing takes the stick's push
    away."""

    def __init__(self, *args, **world):
        WallWorld.__init__(self, *args, **world)
        self.base, self.hops, self.air, self.leaps, self.falls, self.landed = self.eye[2], {}, False, [], 0, None

    def play(self, now, steps):
        for s in steps:
            if s[1] == "press" and s[2][0] == "a-button":
                self.hops[s[0]] = (self.unit()[0], any(q[1] == "press" and q[2][0] == "left-thumb" for q in steps))
        return WallWorld.play(self, now, steps)

    def settle(self):
        WallWorld.settle(self)
        x = self.eye[0]
        if self.held and self.held_line in self.hops:
            frm, crouched = self.hops.pop(self.held_line)
            self.leaps.append((round(frm, 2), round(x, 2)))
            self.air = not crouched and 2.4 <= x <= 3.0 and x - frm >= 0.3
        if 3.0 < x < 3.9:
            if not self.air and self.eye[2] == self.base:
                self.falls += 1
            self.eye[2] = self.base if self.air else self.base - 3.0
        else:
            self.eye[2] = self.base
            if x >= 3.9 and self.landed is None:
                self.landed = self.t
                self.air, self.sticks["left"] = False, (0.0, 0.0)


class SlowGapWorld(GapWorld):
    """GapWorld in which a fall takes a while, and the unit stays over the gap in it: it is at the far side's height for some
    reads."""

    def settle(self):
        GapWorld.settle(self)
        if self.eye[2] < self.base or getattr(self, "down", 0.0):
            self.down = min(3.0, getattr(self, "down", 0.0) + (0.2 if self.sticks["left"] == (0.0, 0.0) else 0.0))
            self.eye[0], self.eye[2] = min(max(self.eye[0], 3.4), 3.8), self.base - self.down


@check
def level_leap_run():
    """A leap: a gap that only a plain jump with a run before it crosses. With the file's `leap` line the place before it is
    come to as before a crouched jump, the unit runs the line's distance, jumps and holds the stick to the landing; with a
    `jump` line in its place it falls each time. A way file's line is read with the distance and without."""
    boxes = {9: ((5.5, 0.0, 0.8), 0.0, (0.8, 1.0, 2.0), 0xffff)}
    base = {"ways": {9: [[1.0, 0.0, 0.0], [2.1, 0.0, 0.0], [4.3, 0.0, 0.0], [5.5, 0.0, 0.0]]}, "holds": {}, "avoid": {},
            "level": None, "start": None, "file": "a way", "runs": [9]}
    w, a = level_world_run(limit=120.0, boxes=boxes, waits=(9,), kind=GapWorld,
                           ways=dict(base, leaps={9: [([4.3, 0.0, 0.0], 0.6)]}))
    rows = [r["what"] for r in a.level.rows]
    assert w.passed and not w.falls and len(w.leaps) == 1 and any("a run of " in r and "and a jump" in r for r in rows), (
        w.passed, w.falls, w.leaps, [r for r in rows if "way" in r][-12:])
    # a landing short of its place: the rest is walked, not leapt, and nothing leads back over the gap
    far = {9: [[1.0, 0.0, 0.0], [2.1, 0.0, 0.0], [4.9, 0.0, 0.0], [5.5, 0.0, 0.0]]}
    s, e = level_world_run(limit=120.0, boxes=boxes, waits=(9,), kind=GapWorld,
                           ways=dict(base, ways=far, leaps={9: [([4.9, 0.0, 0.0], 0.6)]}))
    n = e.level.summary()["way file"]["walked"][0]
    assert s.passed and not s.falls and len(s.leaps) == 1 and n["leaps landed"] == 1, (s.passed, s.falls, s.leaps, n)
    # a fall past the landing's height, short of it, is no landing (the rule left out: it is taken for one)
    keep, landed = way_walk.WAY_LEAP_WAIT, []
    with put_back():
        for wait in (keep, 0.0):
            change(WAY_LEAP_WAIT=wait)
            _, f = level_world_run(limit=60.0, boxes=boxes, waits=(9,), kind=SlowGapWorld,
                                   ways=dict(base, ways=far, leaps={9: [([4.9, 0.0, 0.0], 0.0)]}))
            landed.append(sum(n.get("leaps landed", 0) for n in f.level.summary()["way file"]["walked"]))
    assert landed[0] == 0 and landed[1] >= 1, landed
    c, b = level_world_run(limit=60.0, boxes=boxes, waits=(9,), kind=GapWorld, ways=dict(base, jumps={9: [[4.3, 0.0, 0.0]]}))
    assert not c.passed and c.falls >= 1 and any("was not up" in r["what"] for r in b.level.rows), (c.passed, c.falls)
    with scratch_folder() as d:
        path = os.path.join(d, "way.txt")
        with open(path, "w") as f:
            f.write("level 30\nway 9  1 0 0  2.1 0 0  4.3 0 0  5.5 0 0\nleap 9  4.3 0 0  0.6\nleap 9: 5.5 0 0\n")
        got = way_files.read_ways(path)["leaps"]
    assert got == {9: [([4.3, 0.0, 0.0], 0.6), ([5.5, 0.0, 0.0], common.WAY_LEAP_RUN)]}, got
    return "over at %.1f s, jumped at %.2f after a run from %.2f; %d falls with a crouched jump from standing" % (
        w.landed, w.leaps[0][1], w.leaps[0][0], c.falls)


class ThingWorld(WallWorld):
    """WallWorld with a loose thing 0.88 high on the floor over x 3.0 to 4.0: the player's unit steps up onto it and down
    again."""
    high = 0.88

    def settle(self):
        if not hasattr(self, "ground"):
            self.ground = self.eye[2]
        WallWorld.settle(self)
        self.eye[2] = self.ground + (self.high if 3.0 <= self.eye[0] <= 4.0 else 0.0)


@check
def level_thing():
    """A loose thing on a place of the way: the unit stands 0.88 over the place, on the thing, and is at it: the way goes on
    with no failed push, and the wait passes. With no more room up than down (0.6) the way is given up there."""
    boxes = {9: ((7.0, 0.0, 0.8), 0.0, (0.8, 1.0, 1.0), 0xffff)}
    keep, got = way_walk.WAY_OVER, []
    with put_back():
        for over in (keep, common.WAY_HIGH):
            change(WAY_OVER=over)
            ways = {"ways": {9: [[1.0, 0.0, 0.0], [2.4, 0.0, 0.0], [3.5, 0.0, 0.0], [4.8, 0.0, 0.0], [7.0, 0.0, 0.0]]},
                    "holds": {}, "avoid": {}, "level": None, "start": None, "file": "a way"}
            w, a = level_world_run(limit=160.0, boxes=boxes, waits=(9,), kind=ThingWorld, ways=ways)
            got.append((w, a.level.summary()["way file"]["walked"][0]))
    (w, n), (w2, n2) = got
    assert w.passed and n["failed"] == 0 and n["backs"] == 0, (w.passed, n)
    assert n2["failed"] >= 3 or n2["backs"] > 0, n2
    return "over the thing and on, volume 9 at %.0f s with no failed push; with 0.6 up %d failed, %d steps back" % (
        w.passed[0][1], n2["failed"], n2["backs"])


@check
def level_holes():
    """A way file's "hole" line: a push of any kind that would lead over the hole is turned to pass by its rim. A way whose
    leg crosses the hole is walked round it to the next volume, where without the line, or with the hole on another floor,
    the unit walks straight over the place; a unit on the rim is turned away from the middle, not on to it."""
    class HoleWorld(BackWorld):
        """Notes how near the unit came to the hole's middle."""
        nearest = 99.0

        def read(self):
            BackWorld.read(self)
            self.nearest = min(self.nearest, geometry.flat(self.unit(), (0.5, 3.0)))
    boxes = {9: ((3.0, 2.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff), 12: ((-2.0, 4.0, 0.8), 0.0, (1.2, 0.8, 2.0), 0xffff)}
    got = {}
    for name, holes in (("line", [(0.5, 3.0, 0.0, 0.8)]), ("none", []), ("other floor", [(0.5, 3.0, 5.0, 0.8)])):
        w, a = level_world_run(limit=300.0, boxes=boxes, kind=HoleWorld, cell=0.0, ways={
            "level": None, "start": (0.0, 0.0, 1.0, 0.0), "file": "stand-in", "holds": {}, "avoid": {}, "holes": holes,
            "ways": {12: [[2.5, 2.5, 0.0], [-1.5, 3.5, 0.0], [-2.0, 4.0, 0.0]]}})
        assert [p[0] for p in w.passed] == [9, 12], (name, w.passed, [r["what"] for r in a.level.rows][-8:])
        got[name] = (w.nearest, a.level.holes_passed, w.passed[-1][1])
    assert got["line"][0] >= 0.7 and got["line"][1] >= 1 and all(got[k][0] < 0.4 and not got[k][1] for k in (
        "none", "other floor")), got
    lv = a.level
    lv.ways["holes"] = [(0.5, 3.0, 0.0, 0.8)]
    here = {"unit centre": [0.0, 3.0, 1.0], "direction": [1.0, 0.0, 0.0]}      # (0.5 from the middle, facing it)
    steps, note = lv.past_holes(here, [("stick", ["left", "0.00", "1.00"]), ("stick", ["left", "0", "0"], "+4r")], "a push", 4)
    assert abs(float(steps[0][1][1])) > 0.99 and abs(float(steps[0][1][2])) < 0.01 and "turned 90 degrees" in note and \
        len(steps) == 2, (steps, note)
    away = [("stick", ["left", "0.00", "-1.00"]), ("stick", ["left", "0", "0"], "+4r")]
    assert lv.past_holes(here, away, "a push", 4) == (away, "a push")
    # beside an edge a push that gained nothing jumps only at a place that is higher (a jump on to a window's sill took units out)
    level_ways = lv.ways
    lv.passed.append((0, 12, 0.0))
    for edges, up, want in (((), 0.0, True), ((12,), 0.0, False), ((12,), 0.1, False), ((12,), 0.5, True), ((9,), 0.0, True)):
        lv.ways, lv.target, lv.kept = dict(level_ways, edges=set(edges)), None, None
        assert lv.blind_jump([0.0, 3.0, 1.0], [1.0, 3.0, 1.0 + up]) is want, (edges, up)
    lv.ways = level_ways
    with scratch_folder() as d:
        path = os.path.join(d, "way.txt")
        with open(path, "w") as f:
            f.write("level 30\nstart 0 0 1.6 0\nhole 1 2 3 0.5\nhole 4 5 6 1\n")
        assert way_files.read_ways(path)["holes"] == [(1.0, 2.0, 3.0, 0.5), (4.0, 5.0, 6.0, 1.0)]
    return "past the hole's middle at %.2f with the line, at %.2f without; %d pushes turned; volume 12 at %.0f and %.0f s" % (
        got["line"][0], got["none"][0], got["line"][1], got["line"][2], got["none"][2])
