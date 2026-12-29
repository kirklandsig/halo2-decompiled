"""port/winplay/tests/test_ways.py checks how the player reads a way file and follows its ways.

Start with way_lines for the file format and way_stair for a complete walk. The other checks cover
where the player joins a way, what blocks it, when to wait and where to stand. way_kept_file checks
the third level's recorded ways. way_shared_points checks routes that share a stretch in later levels."""

import math
import os
import re

from winplay import geometry, memory
from winplay.player import choosing, common, level, scripts_read, stands, way_files, way_search
from winplay.tests.support import HERE, change, check, put_back
from winplay.tests.test_goals import way_text
from winplay.tests.worlds import (
    DEFAULT_BOXES, EYE_ABOVE_CENTRE, first_walk, last_rows, level_report_text, read_machine_at, stand_in_ways,
    volume_box)
from winplay.tests.level_worlds import LevelWorld, StairWorld, StandWorld, WallWorld, level_world_run, stair_level


def strip_level():
    """Return settings for level_world_run and a recorded way in world coordinates, with heights above the floor.

    A wall divides two rooms. A railed platform blocks the direct approach to the stairs in the starting room.
    Go through the door at the far end, cross the other room and follow the narrow strip of floor under the
    landing and upper flight. The lower flight starts beneath the target box and rises away from it.
    The upper flight doubles back to the box."""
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
    boxes = {7: ((17.12, 2.77, 3.34), 90.0, (2.02, 3.18, 1.42), common.VOLUME_NONE)}
    way = [(27.25, -0.5, 0.0), (27.2, -2.4, 0.0), (25.3, -3.3, 0.0), (22.7, -4.3, 0.0), (20.4, -3.9, 0.0),
           (18.8, -2.3, 0.0), (17.9, -1.2, 0.0), (17.5, 0.65, 0.0), (17.45, 1.75, 0.0), (17.9, 2.9, 0.0),
           (18.85, 2.8, 0.0), (18.85, 1.5, 0.4), (18.85, 0.3, 0.85), (18.85, -0.35, 1.0), (17.9, -0.35, 1.1),
           (17.35, -0.3, 1.2), (17.35, 0.9, 1.6), (17.35, 1.8, 1.96), (17.0, 2.2, 2.0)]
    return {"boxes": boxes, "walls": tuple(walls), "surfaces": surfaces, "holes": holes,
            "start": [27.25, 0.3, 1.6], "way": way}


def near_box():
    """The boxes of a level with one volume near the start."""
    return {9: DEFAULT_BOXES[9]}


def whole_text(answer):
    """The report's lines for a run's level answer."""
    return level_report_text(answer.level.summary(), answer.level.rows)


def check_way_rule(parsed, name, expected):
    """Check one parsed rule and put its value before the full file in case the runner truncates the message."""
    assert parsed[name] == expected, (name, parsed[name], parsed)


@check
def way_lines():
    """Check the parsed way, hold, avoid, stand and run lines. Errors must identify the file and line number."""
    text = ("# a comment\nlevel 30\nstart 1.5 -2.0 1.0 90\nway 7  1 2 0  3 4 0.5\nway 7: 5 6 1\n"
            "hold 9  global 3 not 0  global 5 is 0  most 120\navoid 7  4.0 -1.0 1.5\nstand 9: 2.5 1.5 0\nrun 7\n")
    got = way_text(text, "way.txt")
    check_way_rule(got, "level", 30)
    check_way_rule(got, "start", (1.5, -2.0, 1.0, 90.0))
    check_way_rule(got, "ways", {7: [[1.0, 2.0, 0.0], [3.0, 4.0, 0.5], [5.0, 6.0, 1.0]]})
    check_way_rule(got, "holds", {9: {"tests": [(3, "not", 0), (5, "is", 0)], "most": 120.0}})
    check_way_rule(got, "avoid", {7: [(4.0, -1.0, 1.5)]})
    check_way_rule(got, "stands", {9: [2.5, 1.5, 0.0]})
    check_way_rule(got, "runs", {7})
    check_way_rule(got, "file", "way.txt")
    alternatives = way_text("way 7: 1 2 3\nor 7 1: 4 5 6\nonward 7 9: 0\n")
    check_way_rule(alternatives, "ors", {7: [[[4, 5, 6]]]})
    check_way_rule(alternatives, "onwards", {7: (9, 0)})
    for bad in ("way 7 1 2\n", "hold 9 global 3 above 0\n", "walk 7 1 2 3\n", "level\n", "hold 9 most 5 6 7 8\n",
                "or 7: 1 4 5 6\n", "onward 7: 9 0\n"):
        try:
            way_text("level 30\n" + bad, "way.txt")
        except ValueError as e:
            assert "line 2 of way.txt" in str(e), e
        else:
            raise AssertionError("read: %r" % bad)


@check
def way_frame():
    """Check that a place of the start's frame goes to the world and back, x forward and y left of the start's facing.
    Also check the watch that script_global_spec() gives for script global 37."""
    # (a start turned 90 degrees faces the world's +y)
    frame = ([1.5, -2.0, 1.0], math.radians(90.0))
    there = geometry.frame_to_world(frame, [2.0, 1.0, 0.5])
    assert all(abs(a - b) < 1e-9 for a, b in zip(there, [0.5, 0.0, 1.5])), there
    assert all(abs(a - b) < 1e-9 for a, b in zip(geometry.world_to_frame(frame, there), [2.0, 1.0, 0.5]))
    spec = scripts_read.script_global_spec(37)
    assert spec == "g_hs_global_values->0x44->0x2214:i32" and not memory.watch_specs([spec])[1]


def places_from_start(settings, places):
    """Measure x and y from the player's start and keep each height above the lowest floor."""
    x0, y0 = settings["start"][:2]
    return [[x - x0, y - y0, z] for x, y, z in places]


def stair_places(settings):
    """Return the route through stair_level() in the player's start frame.
    Go round the platform's east end, past the deck and up both flights. Heights are relative to the
    lowest floor, where the unit's centre starts 1.0 above ground."""
    world = [(1.0, -4.8, 0.0), (3.6, -4.8, 0.0), (3.6, 0.75, 0.0), (0.7, 0.75, 0.0), (-0.7, 0.75, 0.65), (-1.6, 0.75, 1.1),
             (-2.2, 0.8, 1.0), (-2.2, 1.9, 1.0), (-0.9, 1.9, 1.5), (0.4, 1.9, 2.0)]
    return places_from_start(settings, world)


def stair_run(ways, settings=None, limit=400.0):
    """A run to the box over the stair with these ways."""
    return level_world_run(limit=limit, waits=(7,), kind=StairWorld, ways=ways, **(settings or stair_level()))


@check
def way_stair():
    """Checks that the unit joins the recorded way at its first place and climbs both flights to the box without
    searching. The run's first settled reading supplies the start frame. If search alone succeeds, the recorded
    way must take less than half its time."""
    settings = stair_level()
    places = stair_places(settings)
    w0, _ = stair_run(None, settings, 1500.0)
    w1, a1 = stair_run(stand_in_ways({7: places}), settings)
    s1 = a1.level.summary()["way file"]
    n1 = s1["walked"][0]
    assert w1.passed and w1.passed[0][0] == 7 and w1.top >= 1.9, (w1.passed, w1.top, last_rows(a1.level))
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
    """Return the strip_level() settings without the route and a way file for that route.
    Express each point relative to the starting x and y coordinates. Keep its height unchanged."""
    settings = strip_level()
    walked = settings.pop("way")
    return settings, stand_in_ways({7: places_from_start(settings, walked)})


@check
def way_strip():
    """Checks that the unit follows the recorded way through strip_level() to the box without searching or failing
    a push. The way reaches the foot of the stairs from the far room by the strip under the landing.
    The unit reaches all but at most the last place."""
    settings, ways = strip_ways()
    w, a = stair_run(ways, settings, 600.0)
    n = first_walk(a)
    assert w.passed and abs(w.top - 2.0) < 0.01 and n["joined"] == 1 and n["failed"] == 0 and \
        n["reached"] >= len(ways["ways"][7]) - 1 and not a.level.searches, (w.passed, w.top, n)
    return "in %.0f s, %d pushes" % (w.passed[0][1], n["pushes"])


@check
def way_strip_search():
    """Run strip_level() without a recorded way. Require the finer search to take at least one step.
    Report how far the unit gets without requiring it to reach the box."""
    settings, _ = strip_ways()
    with put_back():
        change(LEVEL_SEARCH_MOST=2500.0)
        w, a = level_world_run(limit=1500.0, waits=(7,), kind=StairWorld, cell=2.0, **settings)
    q = a.level.summary()["searches"][0]
    assert q.get("fine") and q["fine"]["steps"] > 0, q
    return "passed at %.0f s" % w.passed[0][1] if w.passed else \
        "not passed in 1,500 s (%d steps, %d finer ones, the unit %.2f up at the most)" % (q["steps"], q["fine"]["steps"], w.top)


@check
def way_start_line():
    """Check that a way file's start line sets the frame of its places.
    A second run turns the frame a quarter and the places back by as much, so the way lies where it did. Its wait
    must pass within 30 s of the first run's."""
    settings = stair_level()
    places, (x, y, z) = stair_places(settings), settings["start"]
    # The simulation starts at eye height. The way file records the unit's centre.
    centre = (x, y, z - EYE_ABOVE_CENTRE)
    w2, a2 = stair_run(stand_in_ways({7: places}, start=(*centre, 0.0)), settings)
    s2 = a2.level.summary()["way file"]
    assert w2.passed and s2["frame from"] == "the way file's start line" and \
        s2["first read"] == [0.0, 0.0, 0.0, 0.0], (w2.passed, s2)
    w3, a3 = stair_run(stand_in_ways({7: [[q[1], -q[0], q[2]] for q in places]}, start=(*centre, 90.0)), settings)
    s3 = a3.level.summary()["way file"]
    assert w3.passed and abs(w3.passed[0][1] - w2.passed[0][1]) < 30.0 and abs(s3["first read"][3] + 90.0) < 0.1, (
        w3.passed, w2.passed, s3)


@check
def way_joined_by_height():
    """Check that a start beside the lower flight's foot joins the way there.
    The way includes another place directly above it at the height of the upper floor."""
    settings = stair_level()
    x, y, z = settings["start"]
    over = stand_in_ways({7: stair_places(settings) + [[0.7 - x, 0.75 - y, 2.0]]}, start=(x, y, z - EYE_ABOVE_CENTRE, 0.0))
    w, a = stair_run(over, dict(settings, start=[1.2, 0.75, z]))
    n = first_walk(a)
    assert w.passed and n["joined"] in (4, 5), (w.passed, n)


# a box 8 ahead, and a way to it through a wall at 4
WALLED_BOX = {9: ((8.0, 0.0, 0.8), 0.0, (1.0, 1.0, 2.0), common.VOLUME_NONE)}
THROUGH = {9: [[2.0, 0.0, 0.0], [3.5, 0.0, 0.0], [6.0, 0.0, 0.0]]}


@check
def way_blocked():
    """A way through a wall is left after its steps back, and the search finds the box."""
    w, a = level_world_run(limit=900.0, boxes=WALLED_BOX, waits=(9,), kind=WallWorld, walls=(((4.0, -6.0), (4.0, 3.0)),),
                           ways=stand_in_ways(THROUGH))
    n = first_walk(a)
    assert w.passed and n["backs"] >= 1 and "gained nothing on place 3" in n["ended"] and a.level.searches, (
        w.passed, n, last_rows(a.level, 10))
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
    """Checks that the unit retries its only wait after a closed door defeats both the recorded way and the search.
    The unit passes through after the door opens."""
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
        w.passed, again, last_rows(a.level, 8))


class SillWorld(WallWorld):
    """WallWorld whose walls are low sills: a push with a jump passes them."""

    JUMP_READS = 4

    def __init__(self, *args, **kw):
        self.jump_lines, self.up, self.crossed = set(), 0, None
        WallWorld.__init__(self, *args, **kw)
        self.sill = self.walls

    def play(self, now, steps):
        self.jump_lines.update(s[0] for s in steps if s[1] == "press" and s[2][0] == "a-button")
        return WallWorld.play(self, now, steps)

    def read(self):
        self.up = self.JUMP_READS if self.held and self.held_line in self.jump_lines else max(0, self.up - 1)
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
    before it. Each push with a jump ends with the stick let go."""
    w, a = sill_run(SillWorld)
    n = first_walk(a)
    assert w.passed and w.crossed and n.get("jumps", 0) >= 1 and n["backs"] <= 1 and not a.level.searches, (
        w.passed, w.crossed, n, last_rows(a.level, 10))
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
    """Checks that the unit follows a nearby way to join one too far away to join directly.
    The first way ends near the start of the second. Without the first way the unit cannot join the second."""
    link = stand_in_ways({9: [[7.0, 0.0, 0.0], [8.0, 0.0, 0.0], [9.0, 0.0, 0.0]],
                          77: [[1.0, 0.0, 0.0], [3.0, 0.0, 0.0], [5.0, 0.0, 0.0], [6.5, 0.0, 0.0]],
                          78: [[20.0, 0.0, 0.0], [21.0, 0.0, 0.0]]})
    far_box = {9: ((9.0, 0.0, 0.8), 0.0, (0.6, 0.6, 2.0), common.VOLUME_NONE)}
    w, a = level_world_run(limit=300.0, boxes=far_box, waits=(9,), ways=link)
    n = first_walk(a)
    assert w.passed and n["joined"] == 1 and n["places"] == 7 and n["with the ways to"] == [77] and \
        n["reached"] >= 5 and not a.level.searches, (w.passed, n)
    text = whole_text(a)
    assert "The way to volume 9 (after the file's way to 77) from" in text, text
    del link["ways"][77]
    w, a = level_world_run(limit=300.0, boxes=far_box, waits=(9,), ways=link)
    n = first_walk(a)
    assert w.passed and n["joined"] is None and "with the ways to" not in n, (w.passed, n)


class HeldWorld(LevelWorld):
    """LevelWorld whose script globals 3 and 5 read as way_hold()'s hold asks from 110 s on."""
    script_globals = {3: lambda t: 1 if t >= 60.0 else 0, 5: lambda t: 0 if t >= 110.0 or t < 30.0 else 1}


def held_ways(most):
    return stand_in_ways({}, holds={9: {"tests": [(3, "not", 0), (5, "is", 0)], "most": most}})


def check_released_hold(world, answer):
    """Check that the player waits for the globals before approaching volume 9 and return the hold record."""
    held = answer.level.summary()["way file"]["held"]
    details = (world.passed, held, answer.level.hops[:2])
    assert world.passed and world.passed[0][1] > 110.0, details
    assert len(held) == 1 and 109.0 <= held[0]["to"] <= 116.0, details
    assert answer.level.hops[0]["read at"] >= 109.0, details
    return held[0]


@check
def way_hold():
    """Hold the player until global 3 is nonzero and global 5 is zero, or until the time limit expires.
    Even with a nearer wait at volume 12, the player stays put and visits volume 9 first."""
    w, a = level_world_run(limit=400.0, boxes=near_box(), waits=(9,), kind=HeldWorld, ways=held_ways(300.0))
    hold = check_released_hold(w, a)
    assert "read as asked (1, 0)" in hold["why"], (w.passed, hold)
    text = whole_text(a)
    assert "A hold on script 40's volume 9 (global 3 not 0 and global 5 is 0; 300 s at most)" in text, text
    two = {**near_box(), 12: ((0.5, -1.5, 0.8), 0.0, (0.4, 0.4, 2.0), common.VOLUME_NONE)}
    w, a = level_world_run(limit=400.0, boxes=two, waits=(9,), kind=HeldWorld, ways=held_ways(300.0), also=(42, 12))
    competing_hold = check_released_hold(w, a)
    hops = a.level.hops
    assert [q["index"] for q in hops] == [9, 12] and hops[1]["read at"] > w.passed[0][1], (
        w.passed, competing_hold, hops[:2])

    class NeverWorld(LevelWorld):
        script_globals = {3: 0, 5: 1}
    w, a = level_world_run(limit=400.0, boxes=near_box(), waits=(9,), kind=NeverWorld, ways=held_ways(50.0))
    c = a.level.summary()["way file"]["held"]
    assert w.passed and len(c) == 1 and "held 5" in c[0]["why"] and 68.0 <= c[0]["to"] <= 78.0, (w.passed, c)
    return "a hold of %.0f s and one ended at its most" % (hold["to"] - hold["from"])


class PlaceWorld(StandWorld):
    """StandWorld whose machine moves only while the unit is within 0.5 of a place just outside the box."""
    spot = (3.6, 2.6)

    def read(self):
        if not self.waits or self.waits[0] != "machine":
            LevelWorld.read(self)
            return
        # Each wait starts a fresh timer. A zero-length wait passes even away from the spot.
        if self.left_s is None:
            self.left_s = self.seconds
        read_machine_at(self, self.spot, reach=0.5)
        if self.left_s <= 0:
            self.passed.append((self.waits.pop(0), round(self.t, 1)))
            self.left_s = None


def check_machine_timer():
    """Time two visits to the edge of the spot and check that the next wait starts with a full timer."""
    world = PlaceWorld([0.0, 0.0, 1.6], {}, ("machine", "machine"), seconds=2 * PlaceWorld.FRAME)
    world.spot = (0.5, 0.0)
    for x in (0.0, -0.1, 0.0, 0.0):
        world.eye[0] = x
        world.read()
    assert world.passed == [("machine", round(3 * world.FRAME, 1))] and world.left_s == world.FRAME, (
        world.passed, world.left_s)
    world = PlaceWorld([0.0, 0.0, 1.6], {}, ("machine",), seconds=0.0)
    world.read()
    assert not world.waits and world.left_s is None, world.waits


@check
def way_stand_place():
    """A stand place: the straight walk ends in the box, and the file's stand line leads just outside it once the
    volume's wait has passed. One out of reach is not walked to."""
    check_machine_timer()
    boxes = {**near_box(), 15: ((7.0, 3.0, 0.8), 0.0, (1.0, 1.0, 2.0), common.VOLUME_NONE)}

    def go(limit, **more):
        w, a = level_world_run(limit=limit, boxes=boxes, waits=(9, "machine", 15), kind=PlaceWorld, ways=stand_in_ways({}, **more))
        return w, a, a.level.summary()["way file"]["stood"]
    w, a, stood = go(300.0, stands={9: [3.6, 2.6, 0.0]})
    assert w.passed_waits() == [9, "machine", 15] and len(stood) == 1 and stood[0]["volume"] == 9 and \
        stood[0]["from"] > 0.5 and 1 <= stood[0]["pushes"] <= stands.STAND_PUSHES and \
        stood[0]["ended"] == "the unit stands there" and stood[0]["left"] <= common.WAY_AT, (w.passed, stood)
    text = whole_text(a)
    assert "The stand place after volume 9's wait, from" in text and "stand places after 9;" in text, text
    without, _, none = go(300.0)
    assert without.passed_waits() == [9] and not none, without.passed
    _, _, far = go(120.0, stands={9: [30.0, 2.6, 0.0]})
    assert len(far) == 1 and far[0]["pushes"] == 0 and "out of reach" in far[0]["ended"], far
    return "walked to in %d push(es)" % stood[0]["pushes"]


@check
def way_avoid():
    """Avoided places are none of the search's cells, and no plan goes through them."""
    extents = [1.0, 1.0, 2.0]
    box = volume_box([6.0, 0.0, 0.8], 0.0, extents)
    grid = ([0.0, 0.0, 1.0], *box, extents, 1.0)
    plain = way_search.WaySearch(*grid)
    round_ = way_search.WaySearch(*grid, avoid=[(3.0, 0.0, 1.2)])
    assert plain.within((3, 0)) and not round_.within((3, 0)) and not round_.within((3, 1)) and \
        round_.within((3, 2)) and round_.summary()["avoided"] == 1
    way_a, way_b = plain.plan((0, 0, 0)), round_.plan((0, 0, 0))
    assert way_a and way_b and (3, 0, 0) in way_a and not any(n[:2] in ((3, 0), (3, 1), (3, -1)) for n in way_b), (
        way_a, way_b)


def check_kept_rules(kept):
    """Check which volumes have each rule in the third level's way file except the stay rule."""
    check_way_rule(kept, "level", 52)
    assert kept["start"] is not None, ("start", kept)
    volumes = sorted(kept["ways"])
    assert volumes == [0, 2, 4, 7, 8, 9, 10, 12, 13, 16, 17, 18, 19, 20, 21, 24, 26, 29, 31, 32, 34, 35, 39, 40,
                       41, 42, 43, 45, 46], ("ways", volumes, kept)
    assert sorted(kept["holds"]) == [13], ("holds", kept["holds"], kept)
    assert [t[0] for t in kept["holds"][13]["tests"]] == [21, 19], ("hold 13", kept["holds"][13], kept)
    check_way_rule(kept, "afters", {16: {"tests": [(31, "not", 0)], "most": 600.0}})
    check_way_rule(kept, "onwards", {
        15: (45, 40.0), 2: (43, 0.0), 17: (41, 0.0), 43: (42, 0.0), 42: (17, 0.0), 41: (40, 0.0),
        40: (39, 0.0), 39: (18, 0.0), 18: (24, 0.0), 24: (19, 0.0), 19: (20, 0.0),
        20: (32, 0.0), 32: (34, 0.0), 34: (35, 0.0), 35: (4, 0.0),
        4: (29, 0.0), 29: (21, 40.0), 23: (21, 0.0), 31: (26, 0.0)})
    assert sorted(kept["jumps"]) == [24, 39], ("jumps", kept["jumps"], kept)
    for volume, places in kept["jumps"].items():
        for place in places:
            assert place in kept["ways"][volume], ("jump", volume, place, kept)
    covers = kept["covers"]
    assert [c["volume"] for c in covers] == [21, 31, 31, 22, 22], ("covers", covers, kept)
    for cover in covers:
        assert len(cover["box"]) in (4, 6), ("cover box", cover, kept)
        assert all(len(q) == 3 for q in cover["places"]), ("cover places", cover, kept)
    assert sorted(kept["avoid"]) == [0], ("avoid", kept["avoid"], kept)
    assert sorted(kept["stands"]) == [28], ("stands", kept["stands"], kept)
    check_way_rule(kept, "runs", {2, 4, 16, 17, 18, 19, 20, 24, 26, 31, 32, 39, 40, 41, 42, 43})


def check_way_links(kept):
    """Check the complete chains to 0 and 42 and the last stretches to 26 and 31."""
    # linked_way lists the destination first, then the preceding ways in reverse walking order.
    _, chain = level.LevelAnswer.linked_way(0, kept)
    assert chain == [0, 10, 9, 8, 7, 13, 12], chain
    # Way 31 leads onto the gun's arm past the last structure change. Way 26 continues across to the lift.
    _, chain = level.LevelAnswer.linked_way(26, kept)
    assert chain[:4] == [26, 31, 21, 29], chain
    # Past the structure change 45, 16, 46 and 2 in turn, and past the change back 43 and 42
    _, chain = level.LevelAnswer.linked_way(42, kept)
    assert chain == [42, 43, 2, 46, 16, 45, 0, 10, 9, 8, 7, 13, 12], chain
    # And on to 20, one after the other (to 4, and in the structure after it to 29, 21 and 31)
    _, chain = level.LevelAnswer.linked_way(31, kept)
    assert chain[:16] == [31, 21, 29, 4, 35, 34, 32, 20, 19, 24, 18, 39, 40, 41, 17, 42], chain


@check
def way_kept_file():
    """Check the third level's recorded ways and rules, the spacing between places and the links between ways.
    The file must contain no map names or map paths."""
    path = os.path.join(HERE, "ways", "level-way.txt")
    kept = way_files.read_ways(path)
    check_kept_rules(kept)
    longest = max(geometry.flat(a, b) for q in kept["ways"].values() for a, b in zip(q, q[1:]))
    assert longest <= 3.5, longest
    for volume, places in kept["ways"].items():
        assert len(places) >= 4, ("too few places", volume, places, longest)
    check_way_links(kept)
    with open(path, encoding="ascii") as f:
        words = set(re.findall(r"[a-z_]+\.map|maps[\\/]", f.read().lower()))
    assert not words, words
    return "%d places" % sum(len(q) for q in kept["ways"].values())


@check
def way_shared_points():
    """Check that routes to different volumes agree where they follow the same path."""
    fourth = way_files.read_ways(os.path.join(HERE, "ways", "level-04.txt"))["ways"]
    assert len(fourth[79]) == 12 and fourth[67] == fourth[79], "ways 67 and 79 to the yard"
    assert fourth[47][-10:] == fourth[50][:10], "ways 47 and 50"
    assert fourth[69][-7:] == fourth[62][:7], "ways 69 and 62"

    sixth = way_files.read_ways(os.path.join(HERE, "ways", "level-06.txt"))
    assert sixth["boards"][80] == sixth["boards"][121][1:], "original boarding spots"
    flights = sixth["flies"]
    assert flights[80][:5] == flights[121][:5], "flights to the landing"

    seventh = way_files.read_ways(os.path.join(HERE, "ways", "level-07.txt"))["ways"]
    assert seventh[18] == seventh[19][:7], "ways 18 and 19 across the bridge"
    assert seventh[73] == seventh[74][:3], "ways 73 and 74 through the lower halls"


@check
def way_hall_cover():
    """Check that both sides of the seventh level's hall lead back to the same cover on the way to 22."""
    ways = way_files.read_ways(os.path.join(HERE, "ways", "level-07.txt"))
    player = level.LevelAnswer({}, None, ways=ways)
    player.index = 22
    for x in (-2.0, 2.0):
        cover = player.cover_near([x, 58.0, 20.0])
        assert cover and cover["volume"] == 21 and cover["places"][-1] == ways["stays"][22], (x, cover)
