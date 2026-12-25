"""port/winplay/tests/test_searching.py: ways looked for: by walking, by the planner, round what stands on a file's way."""

import os
import re
import shutil
import struct

from winplay import geometry, memory, player_report
from winplay.player import common, goals, level, searching, steering, way_files, way_search
from winplay.tests.support import capture, change, check, put_back, scratch, scratch_folder
from winplay.tests.stage import Stage
from winplay.tests.worlds import volume_box
from winplay.tests.level_worlds import StairWorld, WallWorld, level_world_run, stair_level
from winplay.tests.fight_worlds import FightWatcher, SquadWorld, fire_world_run


class DeckWorld(WallWorld):
    """WallWorld with a second floor: a deck HIGH above the floor over the rectangle DECK ((x0, y0), (x1, y1)), the floor
    going on under it, and a ramp over RAMP that rises along x from the floor at its x0 to the deck at its x1 (walled along
    its two sides, and shut at its top for a player under the deck). The player is on the deck only by way of the ramp, and
    falls to the floor off the deck's edge."""

    def __init__(self, start, boxes, waits, scene_end=20.0, also=None, deck=((5.0, -3.0), (12.0, 7.0)),
                 ramp=((1.0, 5.0), (5.0, 7.0)), high=2.4, **world):
        (rx0, ry0), (rx1, ry1) = ramp
        walls = tuple(world.pop("walls", ())) + (((rx0, ry0), (rx1, ry0)), ((rx0, ry1), (rx1, ry1)))
        WallWorld.__init__(self, start, boxes, waits, scene_end, also, walls=walls, **world)
        self.deck, self.ramp, self.high = deck, ramp, high
        self.up, self.on_ramp, self.base, self.climbs = False, False, self.eye[2], 0

    @staticmethod
    def within(p, rect):
        return rect[0][0] <= p[0] <= rect[1][0] and rect[0][1] <= p[1] <= rect[1][1]

    def settle(self):
        was = list(self.was)
        WallWorld.settle(self)
        now = self.eye
        (rx0, _), (rx1, _) = self.ramp
        if self.within(now, self.ramp):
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
        if self.up and not self.on_ramp and not self.within(now, self.deck):
            self.up = False         # off the deck's edge
        if self.on_ramp:
            z = self.high * (self.eye[0] - rx0) / (rx1 - rx0)
        else:
            z = self.high if self.up else 0.0
        self.eye[2] = self.base + z


@check
def level_stair():
    """The finer search near a box on another floor (the stand-in level stair_level(), whose stair is open toward the
    platform: the next level's is not, and the stand-in that has its shape is strip_level(), in level_way): the wide search
    brings the player near the box, the finer one finds the stair's foot, the flights are climbed by steps the same way while
    the unit rises, and the wait passes, from three places of the search's first cell and with three widths of the wide grid;
    the report says so. Without the finer search the same level is not passed from the first of
    them. Then the grid's own rules: its cells near the box only, a cell given up only once every side stood in has failed,
    and the doubt of a straight step."""
    notes = []
    with put_back():
        change(LEVEL_SEARCH_MOST=4000.0, LEVEL_FINE_MOST=3800.0)     # (the stand-in's pushes are slow)
        for cell, (dx, dy) in ((1.5, (0.0, 0.0)), (1.0, (0.8, -0.25)), (2.0, (0.45, -0.9))):
            lvl = stair_level()
            lvl["start"] = [lvl["start"][0] + dx, lvl["start"][1] + dy, 1.6]
            w, a = level_world_run(limit=2500.0, waits=(7,), kind=StairWorld, cell=cell, **lvl)
            s = a.level.summary()
            assert [p[0] for p in w.passed] == [7] and abs(w.top - 2.0) < 0.01, (cell, dx, dy, w.passed, w.top,
                                                                                 s["searches"])
            q = s["searches"][0]
            f = q["fine"]
            assert f["ended"] == "the wait passed" and f["cell"] == 0.5 and f["floor"] == 0.5 and f["near"] == 4.5 \
                and 0 < f["steps"] <= 220 and max(f["floors stood on"]) >= 4 and f["height"][1] >= 1.9, f
            rows = [r["what"] for r in a.level.rows]
            assert any("a finer search begins (cells 0.5 wide, floors 0.5 high, within 4.5 of the box" in x
                       for x in rows) and any(x.startswith("a fine step to cell ") for x in rows), rows[:30]
            text = "\n".join(player_report.level_text(dict(s, rows=a.level.rows)))
            assert "Its finer search near the box from" in text and "it ended: the wait passed" in text, text
            notes.append("cells %g: %d wide steps, %d fine steps (%d failed), passed at %.0f s" % (
                cell, q["steps"], f["steps"], f["failed"], w.passed[0][1]))
        lvl = stair_level()
        w0, a0 = level_world_run(limit=2500.0, waits=(7,), kind=StairWorld, cell=1.5, fine=0.0, **lvl)
        q0 = a0.level.summary()["searches"][0]
        assert not w0.passed and w0.top < 1.5 and "fine" not in q0 and q0["steps"] > 300, (w0.passed, w0.top, q0)
    # the grid's rules
    position, forward, up = volume_box([6.0, 0.0, 3.0], 0.0, [2.0, 2.0, 1.5])
    g = way_search.WaySearch([0.0, 0.0, 1.0], position, forward, up, [2.0, 2.0, 1.5], 0.5, 40, 0.5, 2.0, 3.0, True)
    assert g.within((12, 0)) and g.within((6, 0)) and not g.within((4, 0)) and not g.within((12, 8)), g.round
    assert g.floors == [3, 4, 5] and g.climb == 3.0 and g.summary()["near"] == 2.0, (g.floors, g.climb)
    for x in (10, 11):
        for y in (-1, 0, 1):
            g.stand([0.5 * x, 0.5 * y, 1.0])
    target = (12, 0, 0)
    for a_ in ((11, 1, 0), (11, -1, 0)):
        g.fail(a_, target[:2])
    assert not g.solid(target), "given up before the straight side was tried"
    assert g.doubt(target, True) == -way_search.FINE_SETTLE and g.doubt(target) == way_search.SEARCH_DOUBT and \
        g.doubt((12, 3, 0), True) == 0.0 and g.doubt((12, 3, 0)) == 0.0
    g.fail((11, 0, 0), target[:2])
    assert g.solid(target)
    g.stand([6.0, 0.5, 1.0])            # a cell beside it stood in later: its side is tried before it is solid
    assert not g.solid(target)
    wide = way_search.WaySearch([0.0, 0.0, 1.0], position, forward, up, [2.0, 2.0, 1.5], 0.5)
    for a_ in ((11, 1, 0), (11, -1, 0)):
        wide.fail(a_, target[:2])
    assert wide.doubt(target, True) == 2 * way_search.SEARCH_DOUBT and not wide.solid(target)
    wide.fail((11, 0, 0), target[:2])
    assert wide.solid(target) and wide.within((40, 40)) and not wide.within((49, 0))
    return "; ".join(notes) + "; not passed without it (the unit %.2f up at the most)" % w0.top


@check
def level_search():
    """--answer-level's search for a way round (--level-cell). The grid by itself: the cells to get to inside a turned box's
    footprint, the way planned round steps found shut, a cell taken as solid after three sides, the failed steps forgotten, a
    footprint cell that is not inside, no way within reach. Then against a stand-in level with walls: the straight walk to
    the waited box stops at a wall whose only way round begins behind the player (a pocket); the search finds it, the wait
    passes, and the report says so; with --level-cell 0 the steps aside never get there; a box walled in all round is left
    alone after the search's time, and the next script's wait is answered."""
    import math
    # the grid by itself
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
    assert not s.solid((4, 0, 0)) and (4, 0, 0) in s.visited and s.cols[(4, 0)] == set([0])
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
    assert tiny.goals == set([(5, 5)]), tiny.goals
    # floors: a box 2.4 above is on floors +2 and +3; the way planned there climbs through cells not yet stood in, not
    # through ones stood in on floor 0; a step that worked is kept as where it led
    position, forward, up = volume_box([6.0, 0.0, 3.6], 0.0, [3.0, 3.0, 1.5])
    hi = way_search.WaySearch([0.0, 0.0, 1.0], position, forward, up, [3.0, 3.0, 1.5], 1.0)
    assert hi.floors == [2, 3] and hi.span == (-1, 4), (hi.floors, hi.span)
    way = hi.plan((0, 0, 0))
    assert hi.is_goal(way[-1]) and way[-1][2] == 2 and [n[2] for n in way] == sorted(n[2] for n in way), way
    for x in range(0, 8):
        for y in (-1, 0, 1):
            hi.stand([float(x), float(y), 1.0])     # the floor under the box, all stood on
    assert not hi.is_goal((6, 0, 0)) and hi.plan((6, 0, 0)) is not None
    way = hi.plan((6, 0, 0))
    climb = [n for n in way if n[2] == 1]
    assert climb and all(n[:2] not in hi.cols for n in climb) and hi.is_goal(way[-1]) and way[-1][2] == 2, way
    hi.led((7, 1, 0), (8, 2, 1))
    assert hi.known[((7, 1, 0), (8, 2))] == (8, 2, 1) and ((8, 2, 1), 1.4142) in hi.steps_from((7, 1, 0))
    hi.stand([8.0, 2.0, 1.9])
    assert (8, 2, 1) in hi.visited and hi.summary()["floors stood on"] == [0, 1] and \
        hi.summary()["height"] == [0.0, 0.9]
    # from a place stood in on floor +1, the way goes on from there
    way = hi.plan((8, 2, 1))
    assert way[0] == (8, 2, 1) and hi.is_goal(way[-1]) and len(way) <= 4, way
    # a stand-in level: the box behind a wall, in a pocket whose way out is back the way the player came
    boxes = {12: ((12.0, -3.0, 0.8), 0.0, (6.0, 4.0, 2.0), 0xffff),
             14: ((-14.0, 0.0, 0.8), 0.0, (2.0, 2.0, 2.0), 0xffff)}
    walls = (((6.0, -8.0), (6.0, 4.0)), ((2.0, 4.0), (6.0, 4.0)), ((-4.0, -8.0), (20.0, -8.0)),
             ((20.0, -8.0), (20.0, 10.0)), ((20.0, 10.0), (-4.0, 10.0)), ((-4.0, 10.0), (-4.0, -8.0)))
    w, a = level_world_run(limit=1500.0, boxes=boxes, waits=(12,), kind=WallWorld, walls=walls)
    lv = a.level.summary()
    assert [p[0] for p in w.passed] == [12], (w.passed, lv["searches"], a.level.rows[-6:])
    q = lv["searches"]
    assert len(q) == 1 and q[0]["index"] == 12 and q[0]["script"] == 40 and q[0]["failed"] >= 3 and \
        q[0]["steps"] > q[0]["failed"] and q[0]["inside at"] is not None and q[0]["ended"] == "the wait passed" and \
        5.0 < q[0]["away"] < 7.5 and q[0]["cells"] >= 12 and q[0]["solid"] > 0, q
    # the way in is over the pocket's lid: the player went back from the wall (2 or more behind where the search began) and
    # round it
    assert any(re.match(r"a step to cell -[2-9],", r["what"]) for r in a.level.rows), "never went back"
    assert lv["steps aside"] == 0 and w.bumps > 0 and lv["hops"][0]["search"] is q[0], lv
    text = "\n".join(player_report.level_text(dict(lv, rows=a.level.rows)))
    assert "A search for a way round to volume 12 (script 40's wait) from" in text and \
        "it ended: the wait passed" in text and "inside the box at" in text, text
    rows = [r["what"] for r in a.level.rows]
    assert any("a search for a way round begins (cells 1 wide" in x for x in rows) and \
        any(": failed (" in x for x in rows) and any(x.startswith("a step to cell ") for x in rows), rows[:40]
    found = q[0]
    # every step is the move stick alone: no turn once the search began
    began = found["from"]
    assert not [r for r in a.level.rows if r["run second"] > began and r.get("turned") is not None], "a turn"
    # no search: the steps aside never get round the wall
    w0, a0 = level_world_run(limit=900.0, boxes=boxes, waits=(12,), kind=WallWorld, walls=walls, cell=0)
    l0 = a0.level.summary()
    assert not w0.passed and not l0["searches"] and l0["steps aside"] > 0 and \
        l0["hops"][0]["inside at"] is None and l0["hops"][0]["nearest"] > 5.0, l0
    # walled in all round: left alone after the search's time, the other script's wait next
    closed = (((6.0, -8.0), (6.0, 4.0)), ((6.0, 4.0), (20.0, 4.0)), ((20.0, 4.0), (20.0, -8.0)),
              ((20.0, -8.0), (6.0, -8.0)))
    with put_back():
        change(LEVEL_SEARCH_MOST=120.0)
        w1, a1 = level_world_run(limit=600.0, boxes=boxes, waits=(12,), kind=WallWorld, walls=closed, also=(42, 14))
    l1 = a1.level.summary()
    assert not w1.passed and [40, 12] in l1["left alone"] and l1["searches"][0]["ended"].startswith("no way found in") \
        and [(h["script"], h["index"]) for h in l1["hops"]] == [(40, 12), (42, 14)] and \
        l1["hops"][1]["inside at"] is not None, l1
    # the option's refusal
    with Stage() as stage:
        status, o, err = capture(stage.argv("--dry-run", "--no-data", "--pad", "follow", "--answer-view",
                                            "--answer-device", "--answer-volume", "--scripts", "--answer-level",
                                            "--level-cell", "0.1"), stage.env())
        assert status != 0 and "--level-cell is 0 (no search) or a cell's width" in err, err
        status, o, err = capture(stage.argv("--dry-run", "--no-data", "--pad", "follow", "--answer-view",
                                            "--answer-device", "--answer-volume", "--scripts", "--answer-level",
                                            "--level-cell", "0"), stage.env())
        assert status == 0 and '"cell": 0.0' in o and "no search for a way round" in o, err + o
        assert not os.path.exists(stage.seen), "something ran"
    # a step judged: a slide into a third cell and a cell not reached in LEVEL_SEARCH_TRIES pushes are failures, a free walk
    # through a third cell is none
    lv2 = level.LevelAnswer({"point": 0, "direction": 1, "unit centre": 2}, None, None)
    lv2.search = way_search.WaySearch([0.0, 0.0, 1.0], [8.0, -2.0, 0.0], [1.0, 0.0, 0.0], [0.0, 0.0, 1.0],
                               [4.0, 4.0, 2.0], 1.0)
    lv2.rate_best, lv2.rates, lv2.centre = 0.08, [0.08] * steering.RATE_KEPT, [10.0, 0.0, 1.0]

    def judged(a_, b_, was, now_):
        before = {"point": was + [1.0], "direction": [1.0, 0.0, 0.0], "unit centre": was + [1.0]}
        after = {"point": now_ + [1.0], "direction": [1.0, 0.0, 0.0], "unit centre": now_ + [1.0]}
        lv2.judge(None, {"kind": "walk", "began": 1.0, "ended": 2.0, "before": before, "reads": 12,
                         "note": "the level: a step", "step": ((a_[0], a_[1], 0), b_), "grid": lv2.search}, after, 3.0)
        return ((a_[0], a_[1], 0), b_) in lv2.search.shut
    assert judged((0, 0), (1, 1), [0.0, 0.0], [0.0, 0.6]) and "a slide into cell 0,1" in lv2.rows[-1]["what"]
    assert not judged((0, 0), (1, -1), [0.45, 0.4], [0.779, -0.438])   # ends in cell 1,0 with a free walk's gain
    # (something carries the unit back between the pushes: each gains, none gets there)
    assert not judged((2, 0), (3, 0), [2.0, 0.0], [2.4, 0.0]) and not judged((2, 0), (3, 0), [2.0, 0.0], [2.4, 0.0])
    assert not judged((2, 0), (3, 0), [2.0, 0.0], [2.4, 0.0])
    assert judged((2, 0), (3, 0), [2.0, 0.0], [2.4, 0.0]) and "not there in 4 pushes" in lv2.rows[-1]["what"]
    assert judged((5, 0), (6, 0), [5.0, 0.0], [5.05, 0.0]) and "0.05 nearer of 0.96" in lv2.rows[-1]["what"]
    return "the way round a pocket found in %d steps (%d failed, %d places), inside at %.0f s; none without the " \
        "search; a walled-in box left alone; a step's judging" % (
            found["steps"], found["failed"], found["cells"], found["inside at"])


@check
def level_floors():
    """The search's floors: a stand-in level with a deck 2.4 above the floor, the floor going on under it, and a ramp up to
    it off to one side. The waited box is on the deck. The straight walk ends under the box; the search finds the box on
    floors +2 and +3, tries the cells round about, comes on the ramp, climbs it and walks along the deck into the box; the
    wait passes, and the report gives the floors and the heights."""
    boxes = {12: ((8.5, 0.0, 3.3), 0.0, (3.0, 3.0, 1.5), 0xffff)}
    walls = (((-2.0, -3.5), (12.0, -3.5)), ((12.0, -3.5), (12.0, 8.0)), ((12.0, 8.0), (-2.0, 8.0)),
             ((-2.0, 8.0), (-2.0, -3.5)))
    with put_back():
        change(LEVEL_SEARCH_MOST=3000.0)      # (the stand-in's pushes are slow: 3.6 s each)
        w, a = level_world_run(limit=3200.0, boxes=boxes, waits=(12,), kind=DeckWorld, walls=walls)
    lv = a.level.summary()
    assert [p[0] for p in w.passed] == [12] and w.climbs >= 1 and w.up, (w.passed, w.climbs, lv["searches"],
                                                                         a.level.rows[-5:])
    q = lv["searches"][0]
    assert q["floors"] == [2, 3] and 2 in q["floors stood on"] and 0 in q["floors stood on"] and \
        q["height"][1] >= 2.3 and q["ended"] == "the wait passed" and q["inside at"] is not None, q
    rows = [r["what"] for r in a.level.rows]
    assert any("in the box, on floors +2, +3)" in x for x in rows) and \
        any("floors up)" in x or "floor up)" in x for x in rows), rows[:30]
    text = "\n".join(player_report.level_text(dict(lv, rows=a.level.rows)))
    assert "the box on floors +2, +3 of the search's first" in text and "above where it began" in text, text
    return "under the box at %.0f s, on the deck and inside at %.0f s: %d steps (%d failed), %d places on floors %s" % (
        q["from"], q["inside at"], q["steps"], q["failed"], q["cells"],
        ", ".join("%+d" % k for k in q["floors stood on"]))


@check
def level_plan():
    """The level answer with a planner behind it: the way asked for before the straight walk, walked, asked for again with
    the places that held the unit when it fails, and the search after that; and a planned way to an enemy a stand waits for,
    beyond the straight pushes' leash."""
    class Stub:
        problem = None

        def __init__(self, ways):
            self.ways, self.requests = list(ways), []

        def ask(self, request):
            self.requests.append(request)
            return len(self.requests)

        def answer(self, number):
            got = self.ways[min(number, len(self.ways)) - 1]
            return dict({"id": number, "whole": True, "length": 9.0, "left": 0.0, "seconds": 0.1}, **got)

    class Things:
        """The run's watcher with two objects more: a crate on the leg to the wall and one far from it."""
        mem = True

        def __init__(self, watcher):
            self.watcher = watcher

        def __getattr__(self, name):
            return getattr(self.watcher, name)

        def objects(self, types=memory.OBJECT_UNIT_TYPES, most=memory.OBJECT_MOST):
            return [(70, 11, 0x700000), (71, 11, 0x710000)] if 11 in types else []

        def read_at(self, address, size):
            raw = bytearray(size)
            struct.pack_into("<4f", raw, 0x30, *((2.0, 0.3, 0.8, 0.6) if address == 0x700000 else (2.0, 9.0, 0.8, 0.6)))
            return bytes(raw)

    def with_stub(ways, go, things=False):
        stub, begin = Stub(ways), level.LevelAnswer.__init__

        def noted(self, *args, **kw):
            begin(self, *args, **kw)
            self.planner = stub
            if things:
                self.watcher = Things(self.watcher)
        with put_back():
            level.LevelAnswer.__init__ = noted
            return (stub,) + go()
    # a pocket round the player, open behind it
    walls = [((1.5, -2.0), (1.5, 3.0)), ((1.5, 3.0), (-2.0, 3.0)), ((1.5, -2.0), (-2.0, -2.0))]
    boxes = {9: ((4.0, 0.5, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff)}
    round_ = [[-2.8, 0.0, 0.8, "walk"], [-2.8, -2.8, 0.8, "walk"], [2.6, -2.8, 0.8, "walk"], [4.0, 0.5, 0.8, "walk"]]
    go = lambda: level_world_run(limit=400.0, boxes=boxes, waits=(9,), kind=WallWorld, walls=walls, cell=0)
    p, w, a = with_stub([{"way": round_}], go)
    s = a.level.summary()
    assert [q[0] for q in w.passed] == [9] and len(p.requests) == 1 and p.requests[0]["box"]["extents"] == [1.0, 1.0, 2.0] \
        and s["way file"] is None and len(s["plans"]) == 1 and s["plans"][0]["places"] == 4, (w.passed, s["plans"])
    text = "\n".join(player_report.level_text(dict(s, rows=a.level.rows)))
    assert "A planned way to volume 9 asked for at" in text and "4 places, 9.0 long" in text, text
    # the first way leads into the wall: asked again with what held the unit
    p2, w2, a2 = with_stub([{"way": [[4.0, 0.5, 0.8, "walk"]]}, {"way": round_}], go)
    assert [q[0] for q in w2.passed] == [9] and len(p2.requests) == 2 and not p2.requests[0]["blocked"] and \
        len(p2.requests[1]["blocked"]) == 2 and w2.passed[0][1] > w.passed[0][1], (w2.passed, p2.requests)
    assert not p2.requests[1]["avoid"], p2.requests[1]
    # what stands on the leg that held it is read, told and kept clear of
    p2, w2, a2 = with_stub([{"way": [[4.0, 0.5, 0.8, "walk"]]}, {"way": round_}], go, things=True)
    assert [q[0] for q in w2.passed] == [9] and not p2.requests[0]["avoid"] and [
        [round(x, 2) for x in q] for q in p2.requests[1]["avoid"]] == [[2.0, 0.3, 0.6 + common.THING_ROUND]], p2.requests
    assert any("on that leg stands object 70 of type 11, 0.60 about" in r["what"] for r in a2.level.rows) and \
        [n["held by"][0][:2] for n in a2.level.kept_notes if n.get("held by")] == [[11, 70]], a2.level.kept_notes
    # one that comes with pushes before it that gained nothing (those of a weapon's fetch): it is walked at
    # once, with no search and no straight push in between
    answer, levels = Stub.answer, []

    def late(self, number):
        for lv in levels:
            lv.blocked = lv.no_gain = 99
        return answer(self, number)

    def go6():
        begin = level.LevelAnswer.__init__            # (with_stub's own)

        def noted(self, *args, **kw):
            begin(self, *args, **kw)
            levels.append(self)
        with put_back():
            level.LevelAnswer.__init__ = noted
            return level_world_run(limit=400.0, boxes=boxes, waits=(9,), kind=WallWorld, walls=walls, cell=1.0)
    with put_back(Stub):
        Stub.answer = late
        p7, w7, a7 = with_stub([{"way": round_}], go6)
    told7 = [r["what"] for r in a7.level.rows]
    after = told7[[k for k, x in enumerate(told7) if x.startswith("a planned way to volume 9")][0] + 1]
    assert [q[0] for q in w7.passed] == [9] and len(p7.requests) == 1 and not a7.level.searches and \
        "forward" not in after, (w7.passed, len(p7.requests), a7.level.searches, after)
    # to a place of the file's way too far off to join (its nearest 6.3 away), and on by it
    ways = os.path.join(scratch(), "way.txt")
    try:
        with open(ways, "w") as f:
            f.write("way 9  -4.0 -5.4 -0.2  -0.5 -6.3 -0.2  3.0 -5.6 -0.2  5.5 -5.6 -0.2  8.0 -5.4 -0.2\n")     # (the player starts at height 1)
        go5 = lambda: level_world_run(limit=400.0, boxes={9: ((8.0, -5.4, 0.8),) + boxes[9][1:]}, waits=(9,), kind=WallWorld, walls=walls, cell=0,
                                      ways=way_files.read_ways(ways))
        p5, w5, a5 = with_stub([{"way": [[-2.8, 0.0, 0.8, "walk"], [-4.0, -5.4, 0.8, "walk"]], "via": 0}], go5)
    finally:
        shutil.rmtree(os.path.dirname(ways))
    s5 = a5.level.summary()
    assert [q[0] for q in w5.passed] == [9] and len(p5.requests) == 1 and len(p5.requests[0]["via"]) == 5 and \
        s5["plans"][0]["onto the file's way at"] == 1 and s5["way file"]["walked"][-1]["places"] == 6, (
            w5.passed, p5.requests, s5["plans"], s5["way file"])
    # none at all: asked once, then the straight walk
    p3, w3, a3 = with_stub([{"way": None, "why": "no way"}], go)
    assert not w3.passed and len(p3.requests) == 1 and any("no planned way to volume 9: no way" in r["what"]
                                                          for r in a3.level.rows), (w3.passed, p3.requests)
    # ways asked for from outside: answered in the way file's frame, a line each
    with scratch_folder(prefix="winplay-plan-") as folder:
        ask = os.path.join(folder, goals.PLAN_ASK)
        with open(ask, "w") as f:
            f.write("here 9\n9 1,2,0\nhere 77\nhere\n")
        begin = level.LevelAnswer.__init__

        def with_ask(self, *args, **kw):
            begin(self, *args, **kw)
            self.plan_ask = ask
        with put_back(Stub):
            level.LevelAnswer.__init__, Stub.take = with_ask, Stub.answer
            p6, w6, a6 = with_stub([{"way": round_}], lambda: level_world_run(
                limit=400.0, boxes=boxes, waits=(9,), kind=WallWorld, walls=walls, cell=0, ways={
                    "level": None, "start": (0.0, 0.0, 1.0, 0.0), "ways": {}, "holds": {}, "avoid": {}, "file": "stand-in"}))
        assert not os.path.exists(ask), "the file is taken"
        assert [q[0] for q in w6.passed] == [9] and p6.requests[0]["box"]["extents"] == [1.0, 1.0, 2.0] and \
            p6.requests[1]["to"] == [1.0, 2.0, 1.0], (w6.passed, p6.requests[:2])
        with open(os.path.join(folder, goals.PLAN_TOLD)) as f:
            told = f.read().splitlines()
        assert len(told) == 4 and [x for x in told if x.startswith("here 9: whole; 9.0 long")] and \
            [x for x in told if x.startswith("9 1,2,0: whole")] and sum("not asked" in x for x in told) == 2, told
    # an enemy beyond the leash, a planned way to it
    with put_back():
        change(LEVEL_HUNT_LEASH=5.0)
        p4, w4, lv4 = with_stub(
            [{"way": None}, {"way": [[3.0, 8.0, 1.0, "walk"], [3.0, 13.0, 1.0, "walk"]]}],
            lambda: fire_world_run(watcher=FightWatcher, kind=SquadWorld, foe_until=1e9, fight=True,
                                   foe=(3.0, 16.5, 1.0), foe_shield=0.0, limit=400.0))
    s4 = lv4.summary()
    assert w4.foe_gone is not None and [q[0] for q in w4.passed][0] == 9 and "to" in p4.requests[1] and \
        s4["plans"][1]["enemy"] is not None and s4["plans"][1]["volume"] is None, (w4.foe_gone, w4.passed, s4["plans"])
    text = "\n".join(player_report.level_text(dict(s4, rows=lv4.rows)))
    assert "A planned way to an enemy asked for" in text, text
    return "round the wall in %d places; volume 9 by a planned way at %.0f s, by the second at %.0f s; an " \
        "enemy beyond the leash gone at %.0f s" % (s["plans"][0]["places"], w.passed[0][1], w2.passed[0][1], w4.foe_gone)


@check
def level_detour():
    """A file's way held by what stands on it is come back to. The way asked for leads to one of its next places, DETOUR_ON
    along it or more and clear of the thing read on the leg, and the file's own places go on from there, with their steps
    back; held a second time, a second detour. With no way there a place further on is asked for, and with none at all the volume itself. The file's way here goes on through a gap in a wall that a straight walk to the box
    misses."""
    class Thing:
        mem = True

        def __init__(self, watcher):
            self.watcher = watcher

        def __getattr__(self, name):
            return getattr(self.watcher, name)

        def objects(self, types=memory.OBJECT_UNIT_TYPES, most=memory.OBJECT_MOST):
            return [(70, 11, 0x700000)] if 11 in types else []

        def read_at(self, address, size):
            raw = bytearray(size)
            struct.pack_into("<4f", raw, 0x30, 2.0, 0.0, 0.8, 0.6)
            return bytes(raw)

    class Stub:
        problem = None

        def __init__(self, tell):
            self.tell, self.requests = tell, []

        def ask(self, request):
            self.requests.append(request)
            return len(self.requests)

        def answer(self, number):
            way = self.tell(self.requests[number - 1], number)
            return {"id": number, "whole": bool(way), "way": way, "why": None if way else "no way", "length": 9.0, "left": 0.0,
                    "seconds": 0.1}
    # a wall 2 wide across the way's second leg, and one further on with a gap at y 4
    walls = [((1.8, -1.0), (1.8, 1.0)), ((7.5, -9.0), (7.5, 3.0)), ((7.5, 5.0), (7.5, 14.0))]
    line = [[1.0, 0.0], [3.0, 0.0], [5.0, 0.0], [5.6, 2.0], [6.0, 4.0], [9.0, 4.0], [10.5, 2.0], [11.0, 0.0]]
    boxes = {9: ((11.0, 0.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff)}
    ways = {"level": None, "start": (0.0, 0.0, 1.0, 0.0), "ways": {9: [q + [0.0] for q in line]}, "holds": {}, "avoid": {},
            "file": "stand-in", "runs": {9}}

    def go(tell, more=(), limit=300.0):
        stub, begin = Stub(tell), level.LevelAnswer.__init__

        def noted(self, *args, **kw):
            begin(self, *args, **kw)
            self.planner, self.watcher = stub, Thing(self.watcher)
        with put_back():
            level.LevelAnswer.__init__ = noted
            w, a = level_world_run(limit=limit, boxes=boxes, waits=(9,), kind=WallWorld, walls=walls + list(more), cell=0, ways=ways)
        return stub, w, a.level

    def round_(q, number):
        # round the first wall to the place asked for; to the box itself: none
        return None if "to" not in q else [[0.4, -1.8, 0.8, "walk"], [2.6, -1.8, 0.8, "walk"], list(q["to"][:3]) + ["walk"]]
    p, w, lv = go(round_)
    s, first = lv.summary(), p.requests[0]
    walked = s["way file"]["walked"]
    assert [q[0] for q in w.passed] == [9] and len(p.requests) == 1 and "box" not in first and \
        [round(x, 2) for x in first["avoid"][0]] == [2.0, 0.0, 0.6 + common.THING_ROUND] and len(first["blocked"]) == 2, (
            w.passed, p.requests)
    # (3 on from the place that held it is the way's fourth; 4 of its places are left behind it)
    assert first["to"][:2] == line[3] and [n["places"] for n in walked] == [8, 7] and \
        walked[1]["back on the file's way after"] == 3 and walked[1]["reached"] >= 6 and not s["plans"], (first, walked)
    text = "\n".join(player_report.level_text(dict(s, rows=lv.rows)))
    assert "A detour from " in text and "back to the file's way to volume 9 at 5.6 2.0" in text, text
    # each row of pushes that gained nothing names what stands there
    held = [str(r) for r in lv.rows if "no nearer place" in str(r)]
    assert held and all("(object 70 of type 11 there)" in h for h in held), held
    # held again further on, off the detour: a second detour from there
    p2, w2, lv2 = go(lambda q, n: round_(q, n) if n == 1 else [[4.4, 2.6, 0.8, "walk"], [4.4, 4.2, 0.8, "walk"], list(q["to"][:3]) + ["walk"]] if "to" in q
                     else None, more=[((5.0, 3.0), (6.9, 3.0))])
    d2 = lv2.summary()["way file"]["detours"]
    assert [q[0] for q in w2.passed] == [9] and len(d2) == 2 and p2.requests[1]["to"][:2] == line[5], (w2.passed, d2, p2.requests)
    # no way to the first place asked for: one further on; none at all: the volume, once
    p3, w3, lv3 = go(lambda q, n: None if n == 1 else round_(q, n))
    assert p3.requests[1]["to"][:2] == line[5] and lv3.detours[0]["try"] == 2, (p3.requests, lv3.detours)
    p4, w4, lv4 = go(lambda q, n: None, limit=150.0)
    told = [r["what"] for r in lv4.rows if "no detour back" in r["what"]]
    assert "to" in p4.requests[0] and "box" in p4.requests[-1] and told and not lv4.detours, (p4.requests, told)
    # without the rule: the volume alone is asked for, and the walk straight at it stays at the second wall
    with put_back():
        change(DETOURS=0)
        p5, w5, lv5 = go(round_)
    assert "box" in p5.requests[0] and not w5.passed, (p5.requests, w5.passed)
    return "held on the way's leg 1 to 2, back on it at place 4: volume 9 at %.0f s; held twice: %.0f s; without: not passed in " \
        "300 s" % (w.passed[0][1], w2.passed[0][1])


@check
def level_search_to_way():
    """A unit that stood too far from the way file's way to join it searches; once the search brings it to that way the
    search ends and the way is walked, twice for one wait at most."""
    walls = [((1.5, -2.0), (1.5, 3.0)), ((1.5, 3.0), (-2.0, 3.0)), ((1.5, -2.0), (-2.0, -2.0))]
    boxes = {9: ((12.0, 0.5, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff)}
    # (its nearest place 6.3 from the start, round the pocket's corner)
    line = [[3.0, -5.6, 0.0], [5.0, -5.6, 0.0], [7.0, -4.0, 0.0], [9.0, -2.0, 0.0], [11.0, -0.5, 0.0], [12.0, 0.5, 0.0]]

    def go(path):
        return level_world_run(limit=2400.0, boxes=boxes, waits=(9,), kind=WallWorld, walls=walls, cell=1.0, ways={
            "level": None, "start": (0.0, 0.0, 1.0, 0.0), "ways": {9: path}, "holds": {}, "avoid": {}, "file": "stand-in"})
    w, a = go(line)
    s = a.level.summary()
    assert [q[0] for q in w.passed] == [9] and [x["ended"] for x in s["searches"]] == ["the way file's way was come to"] and \
        s["way file"]["walked"][-1]["joined"] and s["way file"]["walked"][-1]["reached"] >= 2, (
            w.passed, s["searches"], s["way file"]["walked"])
    # a way whose places lead into a wall: joined again twice, then the search is left to find its own
    w2, a2 = go([[-2.6, 0.5, 0.0], [-1.0, 0.5, 0.0], [12.0, 0.5, 0.0]])
    s2 = a2.level.summary()
    joins = [x for x in s2["searches"] if x["ended"] == "the way file's way was come to"]
    assert len(joins) <= searching.SEARCH_JOINS and [q[0] for q in w2.passed] == [9], (s2["searches"], w2.passed)
    # a goal taken out of the file while it is searched for is given up, and the wait for the next one gone for
    with scratch_folder() as d:
        path = os.path.join(d, "way.txt")

        def write(goals):
            with open(path, "w") as f:
                f.write("level 30\nstart 0 0 1 0\ngoals %s\n" % goals)
        write("9 7")

        class Rewritten(WallWorld):
            done = None

            def read(self):
                if self.done is None and self.t >= 120.0:
                    self.done = self.t
                    write("7")
                WallWorld.read(self)
        shut = [((10.0, -2.0), (10.0, 3.0)), ((10.0, 3.0), (14.0, 3.0)), ((14.0, 3.0), (14.0, -2.0)), ((14.0, -2.0), (10.0, -2.0))]
        _, a3 = level_world_run(limit=300.0, boxes={**boxes, 7: ((4.0, 6.0, 0.8), 0.0, (1.0, 1.0, 2.0), 0xffff)}, waits=(9,),
                                also=(42, 7), kind=Rewritten, walls=shut, cell=1.0, ways=way_files.read_ways(path))
        s3 = a3.level.summary()
        assert [h["index"] for h in s3["hops"]] == [9, 7] and s3["searches"][0]["ended"] == "the volume is no goal any more" and \
            120.0 <= s3["searches"][0]["to"] <= 123.0, (s3["hops"], s3["searches"])
    return "searched %.0f s, then %d places of the way, in the box at %.0f s; a way into a wall joined %d times in a search; " \
        "a goal taken out given up %.1f s after" % (
            s["searches"][0]["to"] - s["searches"][0]["from"], s["way file"]["walked"][-1]["reached"], w.passed[0][1],
            len(joins), s3["searches"][0]["to"] - 120.0)
