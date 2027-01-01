"""Test how the player finds a route to a trigger volume when the direct path is blocked.

Start with level_search for a player that explores on foot. level_plan shows how the player uses a planner.
level_detour shows how it gets around an obstacle and rejoins a route from a way file."""

import os
import re
import struct

from winplay import geometry, memory
from winplay.player import common, goals, level, searching, steering, way_files, way_search
from winplay.tests.support import capture, change, check, put_back, scratch_folder
from winplay.tests.stage import Stage
from winplay.tests.worlds import level_report_text, stand_in_ways, volume_box
from winplay.tests.level_worlds import StairWorld, WallWorld, level_world_run, stair_level, still_answer, with_planner
from winplay.tests.fight_worlds import FightWatcher, SquadWorld, fire_world_run


class DeckWorld(WallWorld):
    """WallWorld with a second floor: a deck HIGH above the floor over the rectangle DECK ((x0, y0), (x1, y1)), the floor
    going on under it, and a ramp over RAMP that rises along x from the floor at its x0 to the deck at its x1 (walled along
    its two sides, and shut at its top for a player under the deck). The player is on the deck only by way of the ramp, and
    falls to the floor off the deck's edge.

    Approaching the ramp from under the deck stops the whole move. StairWorld would slide the player
    sideways along the ramp's end, changing the route the search finds."""

    def __init__(self, start, boxes, waits, scene_end=20.0, also=None, deck=((5.0, -3.0), (12.0, 7.0)),
                 ramp=((1.0, 5.0), (5.0, 7.0)), high=2.4, **world):
        (rx0, ry0), (rx1, ry1) = ramp
        walls = tuple(world.pop("walls", ())) + (((rx0, ry0), (rx1, ry0)), ((rx0, ry1), (rx1, ry1)))
        WallWorld.__init__(self, start, boxes, waits, scene_end, also, walls=walls, **world)
        self.deck, self.ramp, self.high = deck, ramp, high
        self.up, self.on_ramp, self.base, self.climbs = False, False, self.eye[2], 0

    def settle(self):
        was = list(self.was)
        WallWorld.settle(self)
        now = self.eye
        (rx0, _), (rx1, _) = self.ramp
        if StairWorld.within(now, self.ramp):
            if not self.on_ramp:
                if was[0] < rx0 or self.up:
                    self.on_ramp = True
                else:               # under the deck, at the ramp's top end: shut
                    self.eye[0], self.eye[1] = was[0], was[1]
                    self.was = list(self.eye)
        elif self.on_ramp:
            self.on_ramp = False
            self.up = now[0] > rx1
            self.climbs += 1 if self.up else 0
        if self.up and not self.on_ramp and not StairWorld.within(now, self.deck):
            self.up = False         # off the deck's edge
        if self.on_ramp:
            z = self.high * (self.eye[0] - rx0) / (rx1 - rx0)
        else:
            z = self.high if self.up else 0.0
        self.eye[2] = self.base + z


def check_stair_grid():
    """Check how the fine and wide grids weigh failed approaches to a stair."""
    target = (12, 0, 0)

    def fail_diagonals(search):
        """Record both failed diagonal approaches before trying the straight step."""
        for start in ((11, 1, 0), (11, -1, 0)):
            search.fail(start, target[:2])

    extents = [2.0, 2.0, 1.5]
    box = volume_box([6.0, 0.0, 3.0], 0.0, extents)
    grid = ([0.0, 0.0, 1.0], *box, extents)
    fine = way_search.WaySearch(*grid, cell=0.5, reach=40, floor=0.5, near=2.0, climb=3.0, every_side=True)
    assert fine.within((12, 0)) and fine.within((6, 0)) and not fine.within((4, 0)) and not fine.within((12, 8)), fine.radius
    assert fine.floors == [3, 4, 5] and fine.climb == 3.0 and fine.summary()["near"] == 2.0, (fine.floors, fine.climb)
    for x in (10, 11):
        for y in (-1, 0, 1):
            fine.stand([0.5 * x, 0.5 * y, 1.0])
    fail_diagonals(fine)
    assert not fine.solid(target), "given up before the straight side was tried"
    assert fine.doubt(target, True) == -way_search.FINE_SETTLE and fine.doubt(target) == way_search.SEARCH_DOUBT and \
        fine.doubt((12, 3, 0), True) == 0.0 and fine.doubt((12, 3, 0)) == 0.0
    fine.fail((11, 0, 0), target[:2])
    assert fine.solid(target)
    fine.stand([6.0, 0.5, 1.0])            # a cell beside it stood in later: its side is tried before it is solid
    assert not fine.solid(target)
    wide = way_search.WaySearch(*grid, cell=0.5)
    fail_diagonals(wide)
    assert wide.doubt(target, True) == 2 * way_search.SEARCH_DOUBT and not wide.solid(target)
    wide.fail((11, 0, 0), target[:2])
    assert wide.solid(target) and wide.within((40, 40)) and not wide.within((49, 0))


@check
def level_stair():
    """Check that a fine search finds the foot of the stairs and gets the player into a box on another floor.
    The wide search brings the player near the box. The player keeps stepping in the same direction while
    climbing each flight. Check that the wait ends and the report records the search for three starting
    positions and three wide grid sizes. Without the fine search the first starting position fails.

    In stair_level() the lower flights run along the platform's side. In strip_level() in test_ways.py
    a rail and a wall block the direct approach from the platform.

    Also check that the fine grid stays near the box and gives up on a cell only after every approach from
    a visited neighbor fails. Check how earlier failures affect the cost of a straight step."""
    notes = []
    with put_back():
        change(LEVEL_SEARCH_MOST=4000.0, LEVEL_FINE_MOST=3800.0)     # (the stand-in's pushes are slow)
        for cell, (dx, dy) in ((1.5, (0.0, 0.0)), (1.0, (0.8, -0.25)), (2.0, (0.45, -0.9))):
            lvl = stair_level()
            lvl["start"] = [lvl["start"][0] + dx, lvl["start"][1] + dy, 1.6]
            w, a = level_world_run(limit=2500.0, waits=(7,), kind=StairWorld, cell=cell, **lvl)
            s = a.level.summary()
            assert w.passed_waits() == [7] and abs(w.top - 2.0) < 0.01, (
                cell, dx, dy, w.passed, w.top, s["searches"])
            search = s["searches"][0]
            fine_search = search["fine"]
            assert fine_search["ended"] == "the wait passed" and fine_search["cell"] == 0.5 and \
                fine_search["floor"] == 0.5 and fine_search["near"] == 4.5, fine_search
            assert 0 < fine_search["steps"] <= 220 and max(fine_search["floors stood on"]) >= 4 and \
                fine_search["height"][1] >= 1.9, fine_search
            rows = [r["what"] for r in a.level.rows]
            assert any("a finer search begins (cells 0.5 wide, floors 0.5 high, within 4.5 of the box" in x
                       for x in rows) and any(x.startswith("a fine step to cell ") for x in rows), rows[:30]
            text = level_report_text(s, a.level.rows)
            assert "Its finer search near the box from" in text and "it ended: the wait passed" in text, text
            notes.append("cells %g: %d wide steps, %d fine steps (%d failed), passed at %.0f s" % (
                cell, search["steps"], fine_search["steps"], fine_search["failed"], w.passed[0][1]))
        lvl = stair_level()
        w0, a0 = level_world_run(limit=2500.0, waits=(7,), kind=StairWorld, cell=1.5, fine=0.0, **lvl)
        wide_search = a0.level.summary()["searches"][0]
        assert not w0.passed and w0.top < 1.5 and "fine" not in wide_search and wide_search["steps"] > 300, (
            w0.passed, w0.top, wide_search)
    check_stair_grid()
    return "; ".join(notes) + "; not passed without it (the unit %.2f up at the most)" % w0.top


@check
def search_grid():
    """The search's grid by itself: the cells to get to inside a turned box's footprint, the way planned round steps found
    shut, a cell taken as solid after three sides, the failed steps forgotten, a footprint cell that is not inside, and no way
    within reach."""
    position, forward, up = volume_box([8.0, 0.0, 1.0], 45.0, [4.0, 2.0, 2.0])
    s = way_search.WaySearch([0.0, 0.0, 1.0], position, forward, up, [4.0, 2.0, 2.0], 1.0)
    assert s.goals and all(geometry.volume_inside(s.middle_of(c) + [1.0], position, forward, up, [4.0, 2.0, 2.0])[0]
                           for c in s.goals) and (8, 0) in s.goals and (6, 0) not in s.goals, sorted(s.goals)
    assert s.floors == [-1, 0, 1] and s.span == (-2, 2), (s.floors, s.span)   # the box 1.0 below to 1.0 above
    assert s.cell_of([0.49, -0.49]) == (0, 0) and s.cell_of([0.51, -0.51]) == (1, -1) and \
        s.middle_of((3, -2)) == [3.0, -2.0] and s.place_of([0.2, 0.1, 1.4]) == (0, 0, 0) and \
        s.place_of([0.2, 0.1, 2.6]) == (0, 0, 2) and s.place_of([0.2, 0.1, 0.4]) == (0, 0, -1)
    way = s.plan((0, 0, 0))
    assert way[0] == (0, 0, 0) and s.is_goal(way[-1]) and len(way) <= 9 and all(n[2] == 0 for n in way), way
    for b in ((4, 0), (4, 1), (4, -1)):
        s.fail((3, 0, 0), b)
    way = s.plan((3, 0, 0))
    assert way[1][:2] in ((3, 1), (3, -1)) and not any((a, b[:2]) in s.shut for a, b in zip(way, way[1:])), way
    assert not s.solid((4, 0, 0))
    s.fail((3, 1, 0), (4, 0))
    s.fail((4, 1, 0), (4, 0))
    assert s.solid((4, 0, 0)) and (4, 0, 0) not in s.plan((3, 0, 0))
    s.stand([4.0, 0.0, 1.0])
    assert not s.solid((4, 0, 0)) and (4, 0, 0) in s.visited and s.visited_floors[(4, 0)] == {0}
    assert s.summary()["failed"] == 5 and s.summary()["shut"] == 5
    s.forgive()
    assert not s.shut and not s.fails and s.forgiven == 1 and s.plan((3, 0, 0))[1][:2] in ((4, 0), (4, 1), (4, -1))
    goal = s.plan((0, 0, 0))[-1]
    assert s.plan(goal) == [goal]
    s.not_goal.add(goal)
    assert s.plan(goal)[-1] != goal and len(s.plan(goal)) == 2
    small = way_search.WaySearch([0.0, 0.0, 0.0], position, forward, up, [4.0, 2.0, 2.0], 1.0, reach=3)
    assert not small.goals and small.plan((0, 0, 0)) is None
    tiny = way_search.WaySearch([0.0, 0.0, 0.0], [5.0, 5.0, 0.0], [1.0, 0.0, 0.0], [0.0, 0.0, 1.0], [0.3, 0.3, 2.0], 1.0)
    assert tiny.goals == {(5, 5)}, tiny.goals


@check
def search_floors():
    """The grid's floors: a box 2.6 above is on floors +2 and +3, and the way planned there climbs through cells not yet stood
    in, not through ones stood in on floor 0; a step that worked is kept as where it led, and a way goes on from a place stood
    in on floor +1."""
    position, forward, up = volume_box([6.0, 0.0, 3.6], 0.0, [3.0, 3.0, 1.5])
    s = way_search.WaySearch([0.0, 0.0, 1.0], position, forward, up, [3.0, 3.0, 1.5], 1.0)
    assert s.floors == [2, 3] and s.span == (-1, 4), (s.floors, s.span)
    way = s.plan((0, 0, 0))
    assert s.is_goal(way[-1]) and way[-1][2] == 2 and [n[2] for n in way] == sorted(n[2] for n in way), way
    for x in range(0, 8):
        for y in (-1, 0, 1):
            s.stand([float(x), float(y), 1.0])      # the floor under the box, all stood on
    way = s.plan((6, 0, 0))
    climb = [n for n in way if n[2] == 1]
    assert not s.is_goal((6, 0, 0)) and climb and all(n[:2] not in s.visited_floors for n in climb) and \
        s.is_goal(way[-1]) and way[-1][2] == 2, way
    s.led((7, 1, 0), (8, 2, 1))
    assert s.known[((7, 1, 0), (8, 2))] == (8, 2, 1) and ((8, 2, 1), 1.4142) in s.steps_from((7, 1, 0))
    s.stand([8.0, 2.0, 1.9])
    assert (8, 2, 1) in s.visited and s.summary()["floors stood on"] == [0, 1] and s.summary()["height"] == [0.0, 0.9]
    way = s.plan((8, 2, 1))
    assert way[0] == (8, 2, 1) and s.is_goal(way[-1]) and len(way) <= 4, way


# a level with a box beyond a pocket whose way out is back the way the player came, another box outside the walls
SEARCH_BOXES = {12: ((12.0, -3.0, 0.8), 0.0, (6.0, 4.0, 2.0), common.VOLUME_NONE),
                14: ((-14.0, 0.0, 0.8), 0.0, (2.0, 2.0, 2.0), common.VOLUME_NONE)}
SEARCH_WALLS = (((6.0, -8.0), (6.0, 4.0)), ((2.0, 4.0), (6.0, 4.0)), ((-4.0, -8.0), (20.0, -8.0)),
                ((20.0, -8.0), (20.0, 10.0)), ((20.0, 10.0), (-4.0, 10.0)), ((-4.0, 10.0), (-4.0, -8.0)))


@check
def level_search():
    """--answer-level's search for a way round (--level-cell): the straight walk to the waited box stops at a wall whose only
    way round begins behind the player; the search finds it, by steps of the move stick alone, the wait passes, and the report
    says so."""
    w, a = level_world_run(limit=1500.0, boxes=SEARCH_BOXES, waits=(12,), kind=WallWorld, walls=SEARCH_WALLS)
    s = a.level.summary()
    assert w.passed_waits() == [12] and len(s["searches"]) == 1, (w.passed, s["searches"], a.level.rows[-6:])
    search = s["searches"][0]
    assert search["index"] == 12 and search["script"] == 40 and search["failed"] >= 3 and search["steps"] > search["failed"] and \
        search["inside at"] is not None and search["ended"] == "the wait passed" and 5.0 < search["away"] < 7.5 and \
        search["places"] >= 12 and search["solid"] > 0, search
    assert s["steps aside"] == 0 and w.bumps > 0 and s["hops"][0]["search"] is search, s
    rows = [r["what"] for r in a.level.rows]
    # (the player went back from the wall, 2 or more behind where the search began)
    assert any(re.match(r"a step to cell -[2-9],", x) for x in rows), "never went back"
    assert any("a search for a way round begins (cells 1 wide" in x for x in rows) and \
        any(": failed (" in x for x in rows), rows[:40]
    assert not [r for r in a.level.rows if r["run second"] > search["from"] and r.get("turned") is not None], "a turn"
    text = level_report_text(s, a.level.rows)
    assert "A search for a way round to volume 12 (script 40's wait) from" in text and \
        "it ended: the wait passed" in text and "inside the box at" in text, text
    return "the way round a pocket found in %d steps (%d failed, %d places), inside at %.0f s" % (
        search["steps"], search["failed"], search["places"], search["inside at"])


@check
def level_search_none():
    """With --level-cell 0 there is no search, and the steps aside never get round the wall. A box walled in all round is left
    alone after the search's time, and the player enters the next script's box while its wait stays open."""
    w, a = level_world_run(limit=900.0, boxes=SEARCH_BOXES, waits=(12,), kind=WallWorld, walls=SEARCH_WALLS, cell=0)
    s = a.level.summary()
    assert not w.passed and not s["searches"] and s["steps aside"] > 0 and \
        s["hops"][0]["inside at"] is None and s["hops"][0]["nearest"] > 5.0, s
    closed = (((6.0, -8.0), (6.0, 4.0)), ((6.0, 4.0), (20.0, 4.0)), ((20.0, 4.0), (20.0, -8.0)), ((20.0, -8.0), (6.0, -8.0)))
    with put_back():
        change(LEVEL_SEARCH_MOST=120.0)
        w, a = level_world_run(limit=600.0, boxes=SEARCH_BOXES, waits=(12,), kind=WallWorld, walls=closed, also=(42, 14))
    s = a.level.summary()
    assert not w.passed and [40, 12] in s["left alone"] and s["searches"][0]["ended"].startswith("no way found in") \
        and [(h["script"], h["index"]) for h in s["hops"]] == [(40, 12), (42, 14)] and \
        s["hops"][1]["inside at"] is not None, s


@check
def level_search_judged():
    """How a step of the search is judged: a slide into a third cell and a cell not reached in SEARCH_TRIES pushes are
    failures, a free walk through a third cell is none."""
    lv = level.LevelAnswer({"point": 0, "direction": 1, "unit center": 2}, None, None)
    lv.search = way_search.WaySearch([0.0, 0.0, 1.0], [8.0, -2.0, 0.0], [1.0, 0.0, 0.0], [0.0, 0.0, 1.0],
                                     [4.0, 4.0, 2.0], 1.0)
    lv.rate_best, lv.rates, lv.center = 0.08, [0.08] * steering.RATE_KEPT, [10.0, 0.0, 1.0]

    def failed(cell, to, was, now):
        """Whether the step from CELL to TO is found shut after a push that moved the unit from WAS to NOW."""
        before, after = [{"point": at + [1.0], "direction": [1.0, 0.0, 0.0], "unit center": at + [1.0]} for at in (was, now)]
        step = (cell + (0,), to)
        lv.judge(None, {"kind": "walk", "began": 1.0, "ended": 2.0, "before": before, "reads": 12,
                        "note": "the level: a step", "step": step, "grid": lv.search}, after, 3.0)
        return step in lv.search.shut
    assert failed((0, 0), (1, 1), [0.0, 0.0], [0.0, 0.6]) and "a slide into cell 0,1" in lv.rows[-1]["what"]
    assert not failed((0, 0), (1, -1), [0.45, 0.4], [0.779, -0.438])   # ends in cell 1,0 with a free walk's gain
    # (something carries the unit back between the pushes: each gains, none gets there)
    pushes = [failed((2, 0), (3, 0), [2.0, 0.0], [2.4, 0.0]) for _ in range(searching.SEARCH_TRIES)]
    assert pushes == [False] * (searching.SEARCH_TRIES - 1) + [True], pushes
    assert f"not there in {searching.SEARCH_TRIES} pushes" in lv.rows[-1]["what"], (pushes, lv.rows[-1])
    assert failed((5, 0), (6, 0), [5.0, 0.0], [5.05, 0.0]) and "0.05 nearer of 0.96" in lv.rows[-1]["what"]


@check
def level_cell_option():
    """--level-cell is 0 for no search or a cell width from 0.25 to 8."""
    level_options = ("--dry-run", "--no-data", "--pad", "follow", "--answer-view", "--answer-device", "--answer-volume",
                     "--scripts", "--answer-level", "--level-cell")
    with Stage() as stage:
        status, o, err = capture(stage.argv(*level_options, "0.1"), stage.env())
        assert status != 0 and "--level-cell is 0 (no search) or a cell's width" in err, err
        status, o, err = capture(stage.argv(*level_options, "0"), stage.env())
        assert status == 0 and '"cell": 0.0' in o and "no search for a way round" in o, err + o
        assert not os.path.exists(stage.seen), "something ran"


@check
def level_floors():
    """The search's floors: a stand-in level with a deck 2.4 above the floor, the floor going on under it, and a ramp up to
    it off to one side. The waited box is on the deck. The straight walk ends under the box; the search finds the box on
    floors +2 and +3, tries the cells round about, comes on the ramp, climbs it and walks along the deck into the box; the
    wait passes, and the report gives the floors and the heights."""
    # A diagonal step under the deck cannot slide along the closed end of the ramp.
    start = [5.1, 6.0, 1.6]
    under = DeckWorld(start, {}, ())
    under.eye[:2] = [4.9, 6.1]
    under.settle()
    assert under.eye == start and not under.on_ramp, under.eye

    boxes = {12: ((8.5, 0.0, 3.3), 0.0, (3.0, 3.0, 1.5), common.VOLUME_NONE)}
    walls = (((-2.0, -3.5), (12.0, -3.5)), ((12.0, -3.5), (12.0, 8.0)), ((12.0, 8.0), (-2.0, 8.0)),
             ((-2.0, 8.0), (-2.0, -3.5)))
    with put_back():
        change(LEVEL_SEARCH_MOST=3000.0)      # (the stand-in's pushes are slow)
        w, a = level_world_run(limit=3200.0, boxes=boxes, waits=(12,), kind=DeckWorld, walls=walls)
    lv = a.level.summary()
    assert w.passed_waits() == [12] and w.climbs >= 1 and w.up, (
        w.passed, w.climbs, lv["searches"], a.level.rows[-5:])
    search = lv["searches"][0]
    assert search["floors"] == [2, 3] and 2 in search["floors stood on"] and 0 in search["floors stood on"] and \
        search["height"][1] >= 2.3 and search["ended"] == "the wait passed" and search["inside at"] is not None, search
    rows = [r["what"] for r in a.level.rows]
    assert any("in the box, on floors +2, +3)" in x for x in rows) and \
        any("floors up)" in x or "floor up)" in x for x in rows), rows[:30]
    text = level_report_text(lv, a.level.rows)
    assert "the box on floors +2, +3 of the search's first" in text and "above where it began" in text, text
    return "under the box at %.0f s, on the deck and inside at %.0f s: %d steps (%d failed), %d places on floors %s" % (
        search["from"], search["inside at"], search["steps"], search["failed"], search["places"],
        ", ".join("%+d" % k for k in search["floors stood on"]))


def planner_reply(number, fields):
    """Build a fresh reply with the fields supplied by the stand-in planner overriding the defaults."""
    return dict({"id": number, "whole": True, "length": 9.0, "left": 0.0, "seconds": 0.1}, **fields)


class WaysStub:
    """Answer requests for ways with WAYS in order, repeating the last. Leave sight requests unanswered."""
    problem = None

    def __init__(self, ways):
        self.ways, self.requests = ways, []

    def ask(self, request):
        if "eye" in request:
            return None                 # (it does not tell what can be seen)
        self.requests.append(request)
        return len(self.requests)

    def answer(self, number):
        got = self.ways[min(number, len(self.ways)) - 1]
        return planner_reply(number, got)

    take = answer


OBJECT_CRATE = 11
FIRST_CRATE = 70
CRATE_RADIUS = 0.6


class CrateWatcher:
    """The run's WATCHER with only crates in its object list, at PLACES (x, y), objects 70 on."""
    mem = True
    BASE, STRIDE = 0x700000, 0x10000

    def __init__(self, watcher, places):
        self.watcher, self.places = watcher, places

    def __getattr__(self, name):
        return getattr(self.watcher, name)

    def objects(self, types=memory.OBJECT_UNIT_TYPES, most=memory.OBJECT_MOST):
        if OBJECT_CRATE not in types:
            return []
        return [(FIRST_CRATE + k, OBJECT_CRATE, self.BASE + self.STRIDE * k) for k in range(len(self.places))]

    def read_at(self, address, size):
        x, y = self.places[(address - self.BASE) // self.STRIDE]
        raw = bytearray(size)
        struct.pack_into("<4f", raw, memory.UNIT_CENTER, x, y, 0.8, CRATE_RADIUS)
        return bytes(raw)


# a pocket round the player, open behind it, volume 9 beyond its wall, and the way round
POCKET = [((1.5, -2.0), (1.5, 3.0)), ((1.5, 3.0), (-2.0, 3.0)), ((1.5, -2.0), (-2.0, -2.0))]
POCKET_BOX = ((4.0, 0.5, 0.8), 0.0, (1.0, 1.0, 2.0), common.VOLUME_NONE)
POCKET_WAY = {"way": [[-2.8, 0.0, 0.8, "walk"], [-2.8, -2.8, 0.8, "walk"], [2.6, -2.8, 0.8, "walk"], [4.0, 0.5, 0.8, "walk"]]}
INTO_THE_WALL = {"way": [[4.0, 0.5, 0.8, "walk"]]}


def pocket_run(answers, begun=None, box=POCKET_BOX, stub=WaysStub, cell=0, **kw):
    """Run the player in the pocket with a planner of the class STUB that gives ANSWERS in turn.
    BEGUN, if given, receives each level answer just after its planner is set.
    Return the requests for ways, the world and the level answer."""
    planner = stub(answers)
    w, a = with_planner(planner, lambda: level_world_run(limit=400.0, boxes={9: box}, waits=(9,), kind=WallWorld, walls=POCKET,
                                                         cell=cell, **kw), begun)
    return planner.requests, w, a.level


def check_planner_restore():
    """Check that even a failed setup leaves the next level with its usual initializer."""
    original_init, planner = level.LevelAnswer.__init__, object()

    def interrupt_plan(answer):
        """Stop as soon as the answer has its planner."""
        assert answer.planner is planner
        raise InterruptedError

    try:
        with_planner(planner, still_answer, interrupt_plan)
    except InterruptedError:
        assert level.LevelAnswer.__init__ is original_init
    else:
        raise AssertionError("the planner setup error was lost")


@check
def level_plan():
    """With a planner behind it the level answer asks for a way before it walks straight, and walks it. One that fails is asked
    for again with the places that held the unit; with none at all it is asked for once, and the straight walk follows."""
    check_planner_restore()
    # Reusing the last route must give each request a fresh reply with its own number.
    partial = WaysStub([{"whole": False, "left": 2.0}])
    first, second = partial.answer(1), partial.answer(2)
    assert first["id"] == 1 and second == dict(first, id=2) and not second["whole"] and second["left"] == 2.0, (
        first, second)
    asked, w, lv = pocket_run([POCKET_WAY])
    s = lv.summary()
    assert w.passed_waits() == [9] and len(asked) == 1 and asked[0]["box"]["extents"] == [1.0, 1.0, 2.0] and \
        s["way file"] is None and len(s["plans"]) == 1 and s["plans"][0]["places"] == 4, (w.passed, s["plans"])
    text = level_report_text(s, lv.rows)
    assert "A planned way to volume 9 asked for at" in text and "4 places, 9.0 long" in text, text
    asked2, w2, _ = pocket_run([INTO_THE_WALL, POCKET_WAY])
    assert w2.passed_waits() == [9] and len(asked2) == 2 and not asked2[0]["blocked"] and \
        len(asked2[1]["blocked"]) == 2 and not asked2[1]["avoid"] and w2.passed[0][1] > w.passed[0][1], (w2.passed, asked2)
    asked3, w3, lv3 = pocket_run([{"way": None, "why": "no way"}])
    assert not w3.passed and len(asked3) == 1 and any("no planned way to volume 9: no way" in r["what"] for r in lv3.rows), (
        w3.passed, asked3)
    return "round the wall in %d places; volume 9 by a planned way at %.0f s, by the second at %.0f s" % (
        s["plans"][0]["places"], w.passed[0][1], w2.passed[0][1])


@check
def level_plan_round_things():
    """Check that the player reports the crate on the blocked part of the route.
    The next request asks the planner to avoid that crate. It leaves out the distant crate."""
    def among_things(lv):
        lv.watcher = CrateWatcher(lv.watcher, ((2.0, 0.3), (2.0, 9.0)))
    asked, w, lv = pocket_run([INTO_THE_WALL, POCKET_WAY], among_things)
    assert w.passed_waits() == [9] and not asked[0]["avoid"] and [
        [round(x, 2) for x in circle] for circle in asked[1]["avoid"]] == [[2.0, 0.3, CRATE_RADIUS + common.THING_ROUND]], asked
    obstacle = f"on that leg stands object {FIRST_CRATE} of type {OBJECT_CRATE}, {CRATE_RADIUS:.2f} about"
    assert any(obstacle in r["what"] for r in lv.rows) and \
        [n["held by"][0][:2] for n in lv.kept_notes if n.get("held by")] == [[OBJECT_CRATE, FIRST_CRATE]], lv.kept_notes


@check
def level_plan_walked_at_once():
    """A plan is walked at once even with high counts of blocked pushes and pushes that gained nothing.
    There is no search or straight push in between."""
    levels = []

    class LateStub(WaysStub):
        def answer(self, number):
            for lv in levels:
                lv.blocked = lv.no_gain = 99
            return WaysStub.answer(self, number)
    asked, w, lv = pocket_run([POCKET_WAY], levels.append, stub=LateStub, cell=1.0)
    told = [r["what"] for r in lv.rows]
    plan = next((k for k, row in enumerate(told) if row.startswith("a planned way to volume 9")), len(told))
    after = told[plan + 1]
    assert w.passed_waits() == [9] and len(asked) == 1 and not lv.searches and "forward" not in after, (
        w.passed, len(asked), lv.searches, after)


@check
def level_plan_onto_way():
    """The way file's way to a volume lies too far off to join (its nearest place 6.3 away): a way is planned to a place of it,
    and the unit goes on by it."""
    # Keep the file available while the player follows the route and checks for changes.
    with scratch_folder(prefix="winplay-plan-") as folder:
        path = os.path.join(folder, "way.txt")
        with open(path, "w") as f:              # (the player starts at height 1)
            f.write("way 9  -4.0 -5.4 -0.2  -0.5 -6.3 -0.2  3.0 -5.6 -0.2  5.5 -5.6 -0.2  8.0 -5.4 -0.2\n")
        asked, w, lv = pocket_run([{"way": [[-2.8, 0.0, 0.8, "walk"], [-4.0, -5.4, 0.8, "walk"]], "via": 0}],
                                  box=((8.0, -5.4, 0.8),) + POCKET_BOX[1:], ways=way_files.read_ways(path))
    s = lv.summary()
    assert w.passed_waits() == [9] and len(asked) == 1 and len(asked[0]["via"]) == 5 and \
        s["plans"][0]["onto the file's way at"] == 1 and s["way file"]["walked"][-1]["places"] == 6, (
            w.passed, asked, s["plans"], s["way file"])


@check
def level_plan_asked():
    """Ways asked for from outside are answered in the way file's frame, a line each, and the file of questions is taken."""
    file = stand_in_ways({}, start=(0.0, 0.0, 1.0, 0.0))
    with scratch_folder(prefix="winplay-plan-") as folder:
        ask = os.path.join(folder, goals.PLAN_ASK)
        with open(ask, "w") as f:
            f.write("here 9\n9 1,2,0\nhere 77\nhere\n")

        def asked_from_outside(lv):
            lv.plan_ask = ask
        asked, w, _ = pocket_run([POCKET_WAY], asked_from_outside, ways=file)
        assert not os.path.exists(ask), "the file of requests was left"
        with open(os.path.join(folder, goals.PLAN_TOLD)) as f:
            told = f.read().splitlines()
    assert w.passed_waits() == [9] and asked[0]["box"]["extents"] == [1.0, 1.0, 2.0] and \
        asked[1]["to"] == [1.0, 2.0, 1.0], (w.passed, asked[:2])
    assert len(told) == 4 and [x for x in told if x.startswith("here 9: whole; 9.0 long")] and \
        [x for x in told if x.startswith("9 1,2,0: whole")] and sum("not asked" in x for x in told) == 2, told


@check
def level_plan_to_enemy():
    """Check that the player follows a planned route to an enemy beyond the limit for direct pursuit.
    The script waits for the enemy squad to die."""
    planner = WaysStub([{"way": None}, {"way": [[3.0, 8.0, 1.0, "walk"], [3.0, 13.0, 1.0, "walk"]]}])
    with put_back():
        change(LEVEL_HUNT_LEASH=5.0)
        w, lv = with_planner(planner, lambda: fire_world_run(watcher=FightWatcher, kind=SquadWorld, foe_until=1e9, fight=True,
                                                             foe=(3.0, 16.5, 1.0), foe_shield=0.0, limit=400.0))
    s = lv.summary()
    assert w.foe_gone is not None and w.passed[0][0] == 9 and "to" in planner.requests[1] and \
        s["plans"][1]["enemy"] is not None and s["plans"][1]["volume"] is None, (w.foe_gone, w.passed, s["plans"])
    text = level_report_text(s, lv.rows)
    assert "A planned way to an enemy asked for" in text, text
    return "gone at %.0f s" % w.foe_gone


# a wall 2 wide across the second leg of the file's way to volume 9, and one further on with a gap at y 4, which a straight walk
# to the box misses
DETOUR_WALLS = [((1.8, -1.0), (1.8, 1.0)), ((7.5, -9.0), (7.5, 3.0)), ((7.5, 5.0), (7.5, 14.0))]
DETOUR_LINE = [[1.0, 0.0], [3.0, 0.0], [5.0, 0.0], [5.6, 2.0], [6.0, 4.0], [9.0, 4.0], [10.5, 2.0], [11.0, 0.0]]


def detour_run(tell, more_walls=(), limit=300.0):
    """Run the player on the way DETOUR_LINE to volume 9, with a crate at the first wall.
    The planner answers a request by TELL(request, its number): a way, or None for no way.
    MORE_WALLS are added to DETOUR_WALLS. Return the requests for ways, the world and the level answer."""
    class TellStub(WaysStub):
        def answer(self, number):
            way = tell(self.requests[number - 1], number)
            return planner_reply(number, {"whole": bool(way), "way": way, "why": None if way else "no way"})

    def beside_crate(lv):
        lv.watcher = CrateWatcher(lv.watcher, ((2.0, 0.0),))
    ways = stand_in_ways({9: [point + [0.0] for point in DETOUR_LINE]}, start=(0.0, 0.0, 1.0, 0.0), runs={9})
    boxes, planner = {9: ((11.0, 0.0, 0.8), 0.0, (1.0, 1.0, 2.0), common.VOLUME_NONE)}, TellStub(())
    w, a = with_planner(planner, lambda: level_world_run(limit=limit, boxes=boxes, waits=(9,), kind=WallWorld, cell=0, ways=ways,
                                                         walls=DETOUR_WALLS + list(more_walls)), beside_crate)
    return planner.requests, w, a.level


def round_first_wall(request, number):
    """Round the first wall to the place asked for; to the box itself no way."""
    return [[0.4, -1.8, 0.8, "walk"], [2.6, -1.8, 0.8, "walk"], request["to"][:3] + ["walk"]] if "to" in request else None


@check
def level_detour():
    """Check that the player gets around an obstacle and rejoins the route from the way file.
    The player first asks for a point at least DETOUR_ON[0] units farther along the route and clear of the obstacle.
    Each further attempt uses the next distance in DETOUR_ON.
    It follows the rest of the file's route from there. With detours disabled it asks only for the volume
    and gets stuck at the second wall on the direct walk."""
    asked, w, lv = detour_run(round_first_wall)
    s, first = lv.summary(), asked[0]
    walked = s["way file"]["walked"]
    assert w.passed_waits() == [9] and len(asked) == 1 and "box" not in first, (w.passed, asked)
    assert [round(x, 2) for x in first["avoid"][0]] == [2.0, 0.0, CRATE_RADIUS + common.THING_ROUND] and \
        len(first["blocked"]) == 2, (w.passed, asked)
    # (the first place at least 3 on from the place that held it is the fourth, with 4 places left)
    assert first["to"][:2] == DETOUR_LINE[3] and [n["places"] for n in walked] == [8, 7] and \
        walked[1]["back on the file's way after"] == 3 and walked[1]["reached"] >= 6 and not s["plans"], (first, walked)
    text = level_report_text(s, lv.rows)
    assert "A detour from " in text and "back to the file's way to volume 9 at 5.6 2.0" in text, text
    held = [str(r) for r in lv.rows if "no nearer place" in str(r)]
    assert held and all(f"(object {FIRST_CRATE} of type {OBJECT_CRATE} there)" in h for h in held), held
    with put_back():
        change(DETOURS=0)
        asked2, w2, _ = detour_run(round_first_wall)
    assert "box" in asked2[0] and not w2.passed, (asked2, w2.passed)
    return "held on the way's leg 1 to 2, back on it at place 4: volume 9 at %.0f s" % w.passed[0][1]


@check
def level_detour_again():
    """Check how the player handles a second obstacle and failed requests for detours.
    At a second obstacle the player takes another detour. If the planner cannot reach the first point
    requested, the player asks for a point farther along the route. If every detour fails, the player
    asks once for a route to the volume itself."""
    def past_both(request, number):
        if number == 1 or "to" not in request:
            return round_first_wall(request, number)
        return [[4.4, 2.6, 0.8, "walk"], [4.4, 4.2, 0.8, "walk"], request["to"][:3] + ["walk"]]
    asked, w, lv = detour_run(past_both, more_walls=[((5.0, 3.0), (6.9, 3.0))])
    detours = lv.summary()["way file"]["detours"]
    assert w.passed_waits() == [9] and len(detours) == 2 and asked[1]["to"][:2] == DETOUR_LINE[5], (
        w.passed, detours, asked)
    asked2, _, lv2 = detour_run(lambda request, number: round_first_wall(request, number) if number > 1 else None)
    assert asked2[1]["to"][:2] == DETOUR_LINE[5] and lv2.detours[0]["try"] == 2, (asked2, lv2.detours)
    asked3, _, lv3 = detour_run(lambda request, number: None, limit=150.0)
    assert "to" in asked3[0] and "box" in asked3[-1] and not lv3.detours and any(
        "no detour back" in r["what"] for r in lv3.rows), (asked3, lv3.detours)
    return "held twice: volume 9 at %.0f s" % w.passed[0][1]


@check
def level_search_to_way():
    """Check when the player stops searching and follows the route in the way file.
    A player too far away to join the route searches until it reaches the route.
    It tries to rejoin the route at most twice per wait. The count resets when the player rereads the file
    and finds that the route to its current target has changed.
    Also check that removing a goal from the file during a search ends that search and sends the player
    to the next goal."""
    boxes = {9: ((12.0, 0.5, 0.8), 0.0, (1.0, 1.0, 2.0), common.VOLUME_NONE)}
    # (its nearest place 6.3 from the start, round the pocket's corner)
    line = [[3.0, -5.6, 0.0], [5.0, -5.6, 0.0], [7.0, -4.0, 0.0], [9.0, -2.0, 0.0], [11.0, -0.5, 0.0], [12.0, 0.5, 0.0]]

    def go(path):
        ways = stand_in_ways({9: path}, start=(0.0, 0.0, 1.0, 0.0))
        return level_world_run(limit=2400.0, boxes=boxes, waits=(9,), kind=WallWorld, walls=POCKET, cell=1.0, ways=ways)
    w, a = go(line)
    s = a.level.summary()
    assert w.passed_waits() == [9] and [x["ended"] for x in s["searches"]] == ["the way file's way was come to"] and \
        s["way file"]["walked"][-1]["joined"] and s["way file"]["walked"][-1]["reached"] >= 2, (
            w.passed, s["searches"], s["way file"]["walked"])
    # a way whose places lead into a wall: joined again twice, then the search is left to find its own
    w2, a2 = go([[-2.6, 0.5, 0.0], [-1.0, 0.5, 0.0], [12.0, 0.5, 0.0]])
    s2 = a2.level.summary()
    joins = [x for x in s2["searches"] if x["ended"] == "the way file's way was come to"]
    assert len(joins) <= searching.SEARCH_JOINS and w2.passed_waits() == [9], (s2["searches"], w2.passed)
    # a goal taken out of the file while it is searched for is given up, and the wait for the next one gone for
    with scratch_folder() as d:
        path = os.path.join(d, "way.txt")

        def write(goals):
            with open(path, "w") as f:
                f.write("level 30\nstart 0 0 1 0\ngoals %s\n" % goals)
        write("9 7")

        remove_goal_at = 120.0

        class Rewritten(WallWorld):
            done = None

            def read(self):
                if self.done is None and self.t >= remove_goal_at:
                    self.done = self.t
                    write("7")
                WallWorld.read(self)
        shut = [((10.0, -2.0), (10.0, 3.0)), ((10.0, 3.0), (14.0, 3.0)), ((14.0, 3.0), (14.0, -2.0)), ((14.0, -2.0), (10.0, -2.0))]
        new_boxes = {**boxes, 7: ((4.0, 6.0, 0.8), 0.0, (1.0, 1.0, 2.0), common.VOLUME_NONE)}
        _, a3 = level_world_run(limit=300.0, boxes=new_boxes, waits=(9,),
                                also=(42, 7), kind=Rewritten, walls=shut, cell=1.0, ways=way_files.read_ways(path))
        s3 = a3.level.summary()
        assert [h["index"] for h in s3["hops"]] == [9, 7] and s3["searches"][0]["ended"] == "the volume is no goal any more" and \
            remove_goal_at <= s3["searches"][0]["to"] <= remove_goal_at + 3.0, (s3["hops"], s3["searches"])
    return "searched %.0f s, then %d places of the way, in the box at %.0f s; a way into a wall joined %d times in a search; " \
        "a goal taken out given up %.1f s after" % (
            s["searches"][0]["to"] - s["searches"][0]["from"], s["way file"]["walked"][-1]["reached"], w.passed[0][1],
            len(joins), s3["searches"][0]["to"] - remove_goal_at)
