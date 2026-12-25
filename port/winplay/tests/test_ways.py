"""port/winplay/tests/test_ways.py: a way file's lines, and the walk along its ways: where it is joined, what blocks it, holds
and stand places."""

import math
import os
import re

from winplay import geometry, memory, player_report
from winplay.player import choosing, common, level, scripts_read, stands, way_files, way_search
from winplay.tests.support import HERE, change, check, put_back, scratch_folder
from winplay.tests.worlds import VolumeWorld, volume_box
from winplay.tests.level_worlds import LevelWorld, StairWorld, StandWorld, WallWorld, level_world_run, stair_level


def strip_level():
    """A stand-in level in which a stair is shut toward the unit: two rooms side by side
    with a wall between them and a door at its far end. In the near room a platform 0.5 high lies between the door and the
    stair, railed on the stair's side, so the stair is shut toward it. The stair stands at the wall's other end: a lower
    flight 1.1 wide whose foot is under the box and which rises away from it to a landing 1.0 up, and an upper flight that
    comes back beside it to the upper floor, where the waited box hangs partly over the lower floor. The foot is reached only
    from the far room, by a strip of floor that passes under the landing and the upper flight to the floor under the box:
    through the door, back along the far room, and up the strip. Gives level_world_run's settings and the walked way (WAY:
    world places with heights above the floor)."""
    def r(x0, y0, x1, y1):
        return ((x0, y0), (x1, y1))
    lower = r(18.3, -0.1, 19.4, 2.4)        # rises toward -y: 0.07 at its foot (y 2.4), 1.0 at the landing
    landing = r(17.0, -0.6, 19.4, -0.1)     # 1.2 at the upper flight's end, 1.0 at the lower one's
    upper = r(17.0, -0.1, 17.7, 1.9)        # rises toward +y: 1.2 to 2.0
    over = r(16.5, 1.9, 17.7, 4.4)          # the upper floor's edge, the floor under the box beneath it
    block = r(19.8, -0.4, 23.9, 5.6)        # the platform
    slope = r(20.4, 5.6, 22.2, 7.0)         # onto it from the near room's left side
    surfaces = [(lower, (1.0, 0.0, -0.372)), (landing, (1.2, -0.2 / 2.4, 0.0)), (upper, (1.2, 0.0, 0.4)),
                (over, (2.0, 0.0, 0.0)), (block, (0.5, 0.0, 0.0)), (slope, (0.5, 0.0, -0.5 / 1.4))]
    holes = [lower, block, slope]
    walls = [r(16.5, -6.5, 29.0, -6.5), r(29.0, -6.5, 29.0, 8.0), r(29.0, 8.0, 16.5, 8.0), r(16.5, 8.0, 16.5, -6.5),
             r(19.4, -1.0, 26.5, -1.0), r(28.0, -1.0, 29.0, -1.0),      # between the rooms; the door 26.5 to 28.0
             r(19.8, -1.0, 19.8, 4.4),                                  # the platform's rail on the stair's side
             r(16.5, 4.4, 19.8, 4.4),                                   # the floor under the box, shut to the near room
             r(19.4, -1.0, 19.4, 2.4),                                  # the lower flight's outer side
             r(18.3, -0.1, 18.3, 1.9)]                                  # and its inner side (entered at its foot)
    boxes = {7: ((17.12, 2.77, 3.34), 90.0, (2.02, 3.18, 1.42), 0xffff)}
    way = [(27.25, -0.5, 0.0), (27.2, -2.4, 0.0), (25.3, -3.3, 0.0), (22.7, -4.3, 0.0), (20.4, -3.9, 0.0),
           (18.8, -2.3, 0.0), (17.9, -1.2, 0.0), (17.5, 0.65, 0.0), (17.45, 1.75, 0.0), (17.9, 2.9, 0.0),
           (18.85, 2.8, 0.0), (18.85, 1.5, 0.4), (18.85, 0.3, 0.85), (18.85, -0.35, 1.0), (17.9, -0.35, 1.1),
           (17.35, -0.3, 1.2), (17.35, 0.9, 1.6), (17.35, 1.8, 1.96), (17.0, 2.2, 2.0)]
    return {"boxes": boxes, "walls": tuple(walls), "surfaces": surfaces, "holes": holes,
            "start": [27.25, 0.3, 1.6], "way": way}


def stand_in_ways(places, **more):
    """A way file as it is read, with the ways PLACES {volume: places} and MORE of its lines."""
    return dict({"level": None, "start": None, "file": "stand-in", "ways": places, "holds": {}, "avoid": {}}, **more)


def near_box():
    """The boxes of a level with one volume near the start."""
    return {9: ((3.0, 2.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff)}


def first_walk(answer):
    """What the way file's first walk came to, for a run's level answer."""
    return answer.level.summary()["way file"]["walked"][0]


def whole_text(answer):
    """The report's lines for a run's level answer."""
    return "\n".join(player_report.level_text(dict(answer.level.summary(), rows=answer.level.rows)))


@check
def way_lines():
    """A way file's lines: the reader takes each kind and refuses any other by its number."""
    text = ("# a comment\nlevel 30\nstart 1.5 -2.0 1.0 90\nway 7  1 2 0  3 4 0.5\nway 7: 5 6 1\n"
            "hold 9  global 3 not 0  global 5 is 0  most 120\navoid 7  4.0 -1.0 1.5\nstand 9: 2.5 1.5 0\nrun 7\n")
    with scratch_folder() as d:
        path = os.path.join(d, "way.txt")
        with open(path, "w") as f:
            f.write(text)
        got = way_files.read_ways(path)
        assert got["level"] == 30 and got["start"] == (1.5, -2.0, 1.0, 90.0) and \
            got["ways"] == {7: [[1.0, 2.0, 0.0], [3.0, 4.0, 0.5], [5.0, 6.0, 1.0]]} and \
            got["holds"] == {9: {"tests": [(3, "not", 0), (5, "is", 0)], "most": 120.0}} and \
            got["avoid"] == {7: [(4.0, -1.0, 1.5)]} and got["stands"] == {9: [2.5, 1.5, 0.0]} and \
            got["runs"] == {7} and \
            got["file"] == "way.txt", got
        for bad in ("way 7 1 2\n", "hold 9 global 3 above 0\n", "walk 7 1 2 3\n", "level\n", "hold 9 most 5 6 7 8\n"):
            with open(path, "w") as f:
                f.write("level 30\n" + bad)
            try:
                way_files.read_ways(path)
            except ValueError as e:
                assert "line 2 of way.txt" in str(e), e
            else:
                raise AssertionError("read: %r" % bad)


@check
def way_frame():
    """A place of the start's frame goes to the world and back, x forward and y left of the start's facing."""
    # (a start turned 90 degrees faces the world's +y)
    frame = ([1.5, -2.0, 1.0], math.radians(90.0))
    there = geometry.frame_to_world(frame, [2.0, 1.0, 0.5])
    assert all(abs(a - b) < 1e-9 for a, b in zip(there, [0.5, 0.0, 1.5])), there
    assert all(abs(a - b) < 1e-9 for a, b in zip(geometry.world_to_frame(frame, there), [2.0, 1.0, 0.5]))
    assert scripts_read.script_global_spec(37) == "g_hs_global_values->0x44->0x2214:i32" and \
        not memory.watch_specs([scripts_read.script_global_spec(37)])[1]


def stair_places(level):
    """The way of level_stair()'s level, in its start's frame: round the platform's east end, under the deck to the lower
    flight's foot, up it to the landing, across, and up the upper flight (heights above the floor; the unit's centre at the
    start is 1.0 above it)."""
    x0, y0 = level["start"][:2]
    world = [(1.0, -4.8, 0.0), (3.6, -4.8, 0.0), (3.6, 0.75, 0.0), (0.7, 0.75, 0.0), (-0.7, 0.75, 0.65), (-1.6, 0.75, 1.1),
             (-2.2, 0.8, 1.0), (-2.2, 1.9, 1.0), (-0.9, 1.9, 1.5), (0.4, 1.9, 2.0)]
    return [[x - x0, y - y0, z] for x, y, z in world]


def stair_run(ways, level=None, limit=400.0):
    """A run to the box over the stair with these ways."""
    return level_world_run(limit=limit, waits=(7,), kind=StairWorld, ways=ways, **(level or stair_level()))


@check
def way_stair():
    """The way of level_stair()'s level is joined at its first place and walked up both flights to the box in a fraction of the
    search's time, from the run's own first settled read."""
    lvl = stair_level()
    places = stair_places(lvl)
    w0, _ = stair_run(None, lvl, 1500.0)
    w1, a1 = stair_run(stand_in_ways({7: places}), lvl)
    s1 = a1.level.summary()["way file"]
    n1 = s1["walked"][0]
    assert w1.passed and w1.passed[0][0] == 7 and w1.top >= 1.9, (w1.passed, w1.top, [r["what"] for r in
                                                                                    a1.level.rows][-12:])
    assert s1["frame from"] == "the run's first settled read" and n1["joined"] == 1 and \
        n1["reached"] >= len(places) - 1 and n1["backs"] == 0 and not a1.level.searches, (s1, a1.level.searches)
    assert not w0.passed or w1.passed[0][1] < 0.5 * w0.passed[0][1], (w0.passed, w1.passed)
    text = whole_text(a1)
    assert "The way file stand-in" in text and "ways to volume 7 (10 places)" in text and \
        "The way to volume 7 from" in text and "joined at place 1" in text, text
    assert any("the way file's way to volume 7: 10 places, joined at place 1" in r["what"] for r in a1.level.rows)
    return "the stair by the way in %.0f s (the search alone: %s)" % (
        w1.passed[0][1], "%.0f s" % w0.passed[0][1] if w0.passed else "not in 1,500 s")


def strip_ways():
    """strip_level() without its way, and that as a way file's."""
    level = strip_level()
    walked, (x0, y0) = level.pop("way"), level["start"][:2]
    return level, stand_in_ways({7: [[x - x0, y - y0, z] for x, y, z in walked]})


@check
def way_strip():
    """strip_level(): the stair shut toward the platform, its foot reached only from the far room by the strip under the
    landing. The way walks it, each place reached, no push failed."""
    real, ways = strip_ways()
    w, a = stair_run(ways, real, 600.0)
    n = first_walk(a)
    assert w.passed and abs(w.top - 2.0) < 0.01 and n["joined"] == 1 and n["failed"] == 0 and \
        n["reached"] >= len(ways["ways"][7]) - 1 and not a.level.searches, (w.passed, w.top, n)
    return "in %.0f s, %d pushes" % (w.passed[0][1], n["pushes"])


@check
def way_strip_search():
    """The search alone on that level: its finer search stays on the near side, never above the platform; how far it came is
    said, not asked for."""
    real, _ = strip_ways()
    with put_back():
        change(LEVEL_SEARCH_MOST=2500.0)
        w, a = level_world_run(limit=1500.0, waits=(7,), kind=StairWorld, cell=2.0, **real)
    q = a.level.summary()["searches"][0]
    assert q.get("fine") and q["fine"]["steps"] > 0, q
    return "passed at %.0f s" % w.passed[0][1] if w.passed else \
        "not passed in 1,500 s (%d steps, %d finer ones, the unit %.2f up at the most)" % (q["steps"], q["fine"]["steps"], w.top)


@check
def way_start_line():
    """A start line gives the same places the file's own frame, also with the frame turned a quarter and the places turned back."""
    lvl = stair_level()
    places, (x, y, z) = stair_places(lvl), lvl["start"]
    w2, a2 = stair_run(stand_in_ways({7: places}, start=(x, y, z - 0.6, 0.0)), lvl)
    s2 = a2.level.summary()["way file"]
    assert w2.passed and s2["frame from"] == "the way file's start line" and \
        s2["first read"] == [0.0, 0.0, 0.0, 0.0], (w2.passed, s2)
    w3, a3 = stair_run(stand_in_ways({7: [[q[1], -q[0], q[2]] for q in places]}, start=(x, y, z - 0.6, 90.0)), lvl)
    s3 = a3.level.summary()["way file"]
    assert w3.passed and abs(w3.passed[0][1] - w2.passed[0][1]) < 30.0 and abs(s3["first read"][3] + 90.0) < 0.1, (
        w3.passed, w2.passed, s3)


@check
def way_joined_by_height():
    """A way whose places lie over each other on two floors: a start beside the lower flight's foot joins it there, not at the
    place over it on the upper floor."""
    lvl = stair_level()
    x, y, z = lvl["start"]
    over = stand_in_ways({7: stair_places(lvl) + [[0.7 - x, 0.75 - y, 2.0]]}, start=(x, y, z - 0.6, 0.0))
    w, a = stair_run(over, dict(lvl, start=[1.2, 0.75, z]))
    n = first_walk(a)
    assert w.passed and n["joined"] in (4, 5), (w.passed, n)


# a box 8 ahead, and a way to it through a wall at 4
WALLED_BOX = {9: ((8.0, 0.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff)}
THROUGH = {9: [[2.0, 0.0, 0.0], [3.5, 0.0, 0.0], [6.0, 0.0, 0.0]]}


@check
def way_blocked():
    """A way through a wall is left after its steps back, and the search finds the box."""
    w, a = level_world_run(limit=900.0, boxes=WALLED_BOX, waits=(9,), kind=WallWorld, walls=(((4.0, -6.0), (4.0, 3.0)),),
                           ways=stand_in_ways(THROUGH))
    n = first_walk(a)
    assert w.passed and n["backs"] >= 1 and "gained nothing on place 3" in n["ended"] and a.level.searches, (
        w.passed, n, [r["what"] for r in a.level.rows][-10:])
    return "%d steps back" % n["backs"]


@check
def way_place_in_a_fall():
    """A place whose height the unit never has (the run that walked the way read it in mid fall): the unit comes under it, and
    goes on at the next place ahead whose height fits, with no step back."""
    w, a = level_world_run(limit=300.0, boxes=near_box(), waits=(9,),
                           ways=stand_in_ways({9: [[1.0, 0.0, 0.0], [2.0, 0.5, 1.5], [2.6, 1.2, 0.0], [3.0, 2.0, 0.0]]}))
    n = first_walk(a)
    assert w.passed and n["backs"] == 0 and n.get("rejoined") == 1 and not a.level.searches, (w.passed, n)
    assert "on at place 3" in "\n".join(r["what"] for r in a.level.rows)


@check
def way_gone_for_again():
    """The wall is a door that opens later: the wait left alone after the way and the search failed is gone for again, nothing
    else being left, and passes."""
    class LaterWorld(WallWorld):
        def read(self):
            if self.t >= 330.0:
                self.walls = []
            WallWorld.read(self)
    with put_back():
        change(LEVEL_SEARCH_MOST=60.0)
        w, a = level_world_run(limit=700.0, boxes=WALLED_BOX, waits=(9,), kind=LaterWorld,
                               walls=(((4.0, -30.0), (4.0, 30.0)),), ways=stand_in_ways(THROUGH))
    again = [r["what"] for r in a.level.rows if "gone for again" in r["what"]]
    assert w.passed and w.passed[0][1] > 330.0 and 1 <= len(again) <= choosing.WAY_AGAIN, (
        w.passed, again, [r["what"] for r in a.level.rows][-8:])


class SillWorld(WallWorld):
    """WallWorld whose walls are low sills: a push with a jump passes them."""

    def __init__(self, *args, **kw):
        self.jump_lines, self.up, self.crossed = set(), 0, None
        WallWorld.__init__(self, *args, **kw)
        self.sill = self.walls

    def play(self, now, steps):
        self.jump_lines.update(s[0] for s in steps if s[1] == "press" and s[2][0] == "a-button")
        return WallWorld.play(self, now, steps)

    def read(self):
        self.up = 4 if self.held and self.held_line in self.jump_lines else max(0, self.up - 1)
        self.walls = [] if self.up else self.sill
        WallWorld.read(self)
        if self.crossed is None and self.unit()[0] > 4.1:
            self.crossed = self.t


def sill_run(kind, **more):
    """A run over a sill at 4 (the way's place before it is 0.15 from its foot: each try from it creeps to the foot)."""
    ways = stand_in_ways({9: [[2.0, 0.0, 0.0], [3.85, 0.0, 0.0], [6.5, 0.0, 0.0]]}, **more)
    return level_world_run(limit=300.0, boxes=WALLED_BOX, waits=(9,), kind=kind, walls=(((4.0, -9.0), (4.0, 9.0)),), ways=ways)


@check
def way_jump():
    """A low sill across the way that only a jump passes: a push that gained nothing is followed by one with a jump. A place
    marked as jumped to: every push at it is a crouched jump, the first one over the sill, and none is made at the places
    before and after it."""
    w, a = sill_run(SillWorld)
    n = first_walk(a)
    assert w.passed and w.crossed and n.get("jumps", 0) >= 1 and n["backs"] <= 1 and not a.level.searches, (
        w.passed, w.crossed, n, [r["what"] for r in a.level.rows][-10:])
    assert "jump" in whole_text(a)
    pressed = []

    class CrouchWorld(SillWorld):
        def play(self, now, steps):
            pressed.append([s[2][0] for s in steps if s[1] == "press"])
            assert ["left", "0", "0"] == steps[-1][2] or not pressed[-1], steps
            return SillWorld.play(self, now, steps)
    marked, b = sill_run(CrouchWorld, jumps={9: [[6.5, 0.0, 0.0]]})
    m, jumped = first_walk(b), [q for q in pressed if q]
    assert marked.passed and marked.crossed and m["backs"] == 0 and 1 <= len(jumped) <= 5 and \
        all(q == ["a-button", "left-thumb"] for q in jumped) and m["jumps"] == len(jumped) and \
        marked.crossed <= w.crossed + 12.0, (marked.passed, marked.crossed, w.crossed, m, pressed)
    assert any("with a crouched jump" in r["what"] for r in b.level.rows)


@check
def way_not_near():
    """A way no place of which is near is not joined, and a file for another level is not used: the box is found without."""
    far = stand_in_ways({9: [[40.0, 40.0, 0.0], [41.0, 40.0, 0.0]]})
    w, a = level_world_run(limit=300.0, boxes=near_box(), waits=(9,), ways=far)
    n = first_walk(a)
    assert w.passed and n["joined"] is None and "no place of it within" in n["ended"], (w.passed, n)
    w, a = level_world_run(limit=300.0, boxes=near_box(), waits=(9,), ways=dict(far, level=99))
    s = a.level.summary()["way file"]
    assert w.passed and not s["walked"] and "this one has 30" in s["not used"], s


@check
def way_linked():
    """A way no place of which is near, led to by another of the file's ways (its last place by this one's first), is joined at
    that one's place and walked through both, as by a unit set back to an earlier place."""
    link = stand_in_ways({9: [[7.0, 0.0, 0.0], [8.0, 0.0, 0.0], [9.0, 0.0, 0.0]],
                          77: [[1.0, 0.0, 0.0], [3.0, 0.0, 0.0], [5.0, 0.0, 0.0], [6.5, 0.0, 0.0]],
                          78: [[20.0, 0.0, 0.0], [21.0, 0.0, 0.0]]})
    far_box = {9: ((9.0, 0.0, 0.8), 0.0, (0.6, 0.6, 2.0), 0xffff)}
    w, a = level_world_run(limit=300.0, boxes=far_box, waits=(9,), ways=link)
    n = first_walk(a)
    assert w.passed and n["joined"] == 1 and n["places"] == 7 and n["with the ways to"] == [77] and \
        n["reached"] >= 5 and not a.level.searches, (w.passed, n)
    assert "The way to volume 9 (after the file's way to 77) from" in whole_text(a), whole_text(a)
    del link["ways"][77]
    w, a = level_world_run(limit=300.0, boxes=far_box, waits=(9,), ways=link)
    n = first_walk(a)
    assert w.passed and n["joined"] is None and "with the ways to" not in n, (w.passed, n)


class HeldWorld(LevelWorld):
    """LevelWorld whose script globals 3 and 5 read as way_hold()'s hold asks from 110 s on."""
    script_globals = {3: lambda t: 1 if t >= 60.0 else 0, 5: lambda t: 0 if t >= 110.0 or t < 30.0 else 1}


def held_ways(most):
    return stand_in_ways({}, holds={9: {"tests": [(3, "not", 0), (5, "is", 0)], "most": most}})


@check
def way_hold():
    """A hold: the walk to volume 9 begins only once global 3 is set and global 5 reads 0. With another script's wait nearer
    the unit all the while nothing is gone for until the hold ends, and then the held wait first. It ends at its most."""
    w, a = level_world_run(limit=400.0, boxes=near_box(), waits=(9,), kind=HeldWorld, ways=held_ways(300.0))
    h = a.level.summary()["way file"]["held"]
    assert w.passed and w.passed[0][1] > 110.0 and len(h) == 1 and 109.0 <= h[0]["to"] <= 116.0 and \
        "read as asked (1, 0)" in h[0]["why"] and a.level.hops[0]["read at"] >= 109.0, (w.passed, h)
    text = whole_text(a)
    assert "A hold on script 40's volume 9 (global 3 not 0 and global 5 is 0; 300 s at most)" in text, text
    two = {**near_box(), 12: ((0.5, -1.5, 0.8), 0.0, (0.4, 0.4, 2.0), 0xffff)}
    w, a = level_world_run(limit=400.0, boxes=two, waits=(9,), kind=HeldWorld, ways=held_ways(300.0), also=(42, 12))
    b, hops = a.level.summary()["way file"]["held"], a.level.hops
    assert w.passed and w.passed[0][1] > 110.0 and len(b) == 1 and 109.0 <= b[0]["to"] <= 116.0 and \
        hops[0]["index"] == 9 and hops[0]["read at"] >= 109.0 and [q["index"] for q in hops] == [9, 12] and \
        hops[1]["read at"] > w.passed[0][1], (w.passed, b, hops[:2])

    class NeverWorld(LevelWorld):
        script_globals = {3: 0, 5: 1}
    w, a = level_world_run(limit=400.0, boxes=near_box(), waits=(9,), kind=NeverWorld, ways=held_ways(50.0))
    c = a.level.summary()["way file"]["held"]
    assert w.passed and len(c) == 1 and "held 5" in c[0]["why"] and 68.0 <= c[0]["to"] <= 78.0, (w.passed, c)
    return "a hold of %.0f s and one ended at its most" % (h[0]["to"] - h[0]["from"])


class PlaceWorld(StandWorld):
    """StandWorld whose machine moves only while the unit is within 0.5 of one place of the box."""
    spot = (3.6, 2.6)

    def __init__(self, start, boxes, waits_for, scene_end=20.0, also=None, **world):
        StandWorld.__init__(self, start, boxes, waits_for, scene_end=scene_end, also=also, **world)

    def read(self):
        if not self.waits or self.waits[0] != "machine":
            LevelWorld.read(self)
            return
        VolumeWorld.read(self)
        if self.left_s is None:
            self.left_s = self.seconds
        if geometry.flat(self.unit(), self.spot) <= 0.5:
            self.left_s -= self.FRAME
        if self.left_s <= 0:
            self.passed.append((self.waits.pop(0), round(self.t, 1)))
            self.left_s = None


@check
def way_stand_place():
    """A stand place: the straight walk ends elsewhere in the box, and the file's stand line leads to the place once the
    volume's wait has passed. One out of reach is not walked to."""
    boxes = {**near_box(), 15: ((7.0, 3.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff)}

    def go(limit, **more):
        w, a = level_world_run(limit=limit, boxes=boxes, waits=(9, "machine", 15), kind=PlaceWorld, ways=stand_in_ways({}, **more))
        return w, a, a.level.summary()["way file"]["stood"]
    w, a, stood = go(300.0, stands={9: [3.6, 2.6, 0.0]})
    assert [k for k, _ in w.passed] == [9, "machine", 15] and len(stood) == 1 and stood[0]["volume"] == 9 and \
        stood[0]["from"] > 0.5 and 1 <= stood[0]["pushes"] <= stands.STAND_PUSHES and \
        stood[0]["ended"] == "the unit stands there" and stood[0]["left"] <= common.WAY_AT, (w.passed, stood)
    text = whole_text(a)
    assert "The stand place after volume 9's wait, from" in text and "stand places after 9;" in text, text
    without, _, none = go(300.0)
    assert [k for k, _ in without.passed] == [9] and not none, without.passed
    _, _, far = go(120.0, stands={9: [30.0, 2.6, 0.0]})
    assert len(far) == 1 and far[0]["pushes"] == 0 and "out of reach" in far[0]["ended"], far
    return "walked to in %d push(es)" % stood[0]["pushes"]


@check
def way_avoid():
    """Avoided places are none of the search's cells, and no plan goes through them."""
    box = volume_box([6.0, 0.0, 0.8], 0.0, [1.0, 1.0, 2.0])
    plain = way_search.WaySearch([0.0, 0.0, 1.0], box[0], box[1], box[2], [1.0, 1.0, 2.0], 1.0)
    round_ = way_search.WaySearch([0.0, 0.0, 1.0], box[0], box[1], box[2], [1.0, 1.0, 2.0], 1.0, avoid=[(3.0, 0.0, 1.2)])
    assert plain.within((3, 0)) and not round_.within((3, 0)) and not round_.within((3, 1)) and \
        round_.within((3, 2)) and round_.summary()["avoided"] == 1
    way_a, way_b = plain.plan((0, 0, 0)), round_.plan((0, 0, 0))
    assert way_a and way_b and (3, 0, 0) in way_a and not any(n[:2] in ((3, 0), (3, 1), (3, -1)) for n in way_b), (
        way_a, way_b)


@check
def way_kept_file():
    """The third level's kept file: a way each for its volumes, whose places follow each other closely, and each way led to by
    those before it, so that a unit set back anywhere joins it. It names no map."""
    kept = way_files.read_ways(os.path.join(HERE, "ways", "level-way.txt"))
    assert kept["level"] == 52 and kept["start"] is not None and \
        sorted(kept["ways"]) == [0, 2, 4, 7, 8, 9, 10, 12, 13, 16, 17, 18, 19, 20, 21, 24, 26, 29, 31, 32, 34, 35, 39, 40,
                                 41, 42, 43, 45, 46] and \
        sorted(kept["holds"]) == [13] and \
        kept["afters"] == {16: {"tests": [(31, "not", 0)], "most": 600.0}} and \
        kept["onwards"] == {15: (45, 40.0), 2: (43, 0.0), 17: (41, 0.0), 43: (42, 0.0), 42: (17, 0.0), 41: (40, 0.0),
                             40: (39, 0.0), 39: (18, 0.0), 18: (24, 0.0), 24: (19, 0.0), 19: (20, 0.0),
                             20: (32, 0.0), 32: (34, 0.0), 34: (35, 0.0), 35: (4, 0.0),
                             4: (29, 0.0), 29: (21, 40.0), 23: (21, 0.0),
                             31: (26, 0.0)} and \
        all(q in kept["ways"][v] for v, places in kept["jumps"].items() for q in places) and \
        sorted(kept["jumps"]) == [24, 39] and [c["volume"] for c in kept["covers"]] == [
            21, 31, 31, 22, 22] and \
        all(len(c["box"]) in (4, 6) and all(len(q) == 3 for q in c["places"]) for c in kept["covers"]) and \
        [t[0] for t in kept["holds"][13]["tests"]] == [21, 19] and sorted(kept["avoid"]) == [0] and \
        sorted(kept["stands"]) == [28] and kept["runs"] == {
            2, 4, 16, 17, 18, 19, 20, 24, 26, 31, 32, 39, 40, 41, 42, 43}, kept
    longest = max(geometry.flat(a, b) for q in kept["ways"].values() for a, b in zip(q, q[1:]))
    assert longest <= 3.5 and all(len(q) >= 4 for q in kept["ways"].values()), longest
    # The way to volume 0 is led to by the ways to 10, 9, 8, 7, 13 and 12, so a unit set back anywhere on them joins it
    assert level.LevelAnswer.linked_way(0, kept)[1] == [0, 10, 9, 8, 7, 13, 12], level.LevelAnswer.linked_way(0, kept)[1]
    # The lift past the last structure change is come to by the gun's arm, which 31's way leads out on
    assert level.LevelAnswer.linked_way(26, kept)[1][:4] == [26, 31, 21, 29], level.LevelAnswer.linked_way(26, kept)[1]
    # Past the structure change 45, 16, 46 and 2 in turn, and past the change back 43 and 42
    assert level.LevelAnswer.linked_way(42, kept)[1] == [42, 43, 2, 46, 16, 45, 0, 10, 9, 8, 7, 13, 12], \
        level.LevelAnswer.linked_way(42, kept)[1]
    # And on to 20, one after the other (to 4, and in the structure after it to 29, 21 and 31)
    assert level.LevelAnswer.linked_way(31, kept)[1][:16] == [
        31, 21, 29, 4, 35, 34, 32, 20, 19, 24, 18, 39, 40, 41, 17, 42], level.LevelAnswer.linked_way(31, kept)[1]
    with open(os.path.join(HERE, "ways", "level-way.txt"), encoding="ascii") as f:
        words = set(re.findall(r"[a-z_]+\.map|maps[\\/]", f.read().lower()))
    assert not words, words
    return "%d places" % sum(len(q) for q in kept["ways"].values())
