"""Check how the planner builds floor grids and finds routes over them.
Start with answers_of_the_process for the planner process on a made-up map.
Start with grid_of for routes on hand-built floors and region_of_a_structure for the bounds of a grid."""
import argparse
import fcntl
import io
import math
import os
import struct
import subprocess
import sys
import threading
import time
from types import SimpleNamespace

import planner
import menu_fight
from driver.geometry import level_box
from planner import client
from planner.floors import DROP, JUMP, MARGIN, OVER, UNDER, Floors, Frame, Region, movement
from planner.map_file import MapFile
from planner.search import Grid, Search, off_box, off_point, within
from tests.common import a_driver, check
from tests.maps import write_made_up_map
from tests.worlds import made_up_level

AXES = ((1.0, 0.0, 0.0), (0.0, 1.0, 0.0), (0.0, 0.0, 1.0))
WORLD = Frame((10.0, 20.0, 5.0), math.radians(90.0)).world          # the made-up map's start
START = WORLD((0.5, -1.5, 0.0))


def made_up_map(name):
    """A folder with the made-up map file in it, and the path for its floors."""
    folder, _, _ = write_made_up_map(name)
    return folder, os.path.join(folder, "grids")


def check_tag_references():
    """Check how MapFile.tag_of finds a tag by a reference, which is a group and an index. It skips a reference whose
    entry in the table has another group, and it uses only the low half of the index."""
    group = int.from_bytes(b"hlmt", "big")
    references = struct.pack("<4I", group, 0, group, 0x80000001)
    entries = struct.pack("<8I", 0, 0, 123, 0, group, 1, 456, 0)
    memory = MapFile.__new__(MapFile)
    memory.instances = len(references)
    data = references + entries
    memory.file, memory.start, memory.size = io.BytesIO(data), 0, len(data)
    memory.parts = [(0, len(data), 0)]
    assert memory.tag_of(0, b"hlmt", 8) == 0
    assert memory.tag_of(0, b"hlmt", len(references)) == 456


@check
def answers_of_the_process():
    """Check how the planner process answers route requests and reuses saved floor grids.
    Ask for routes to a volume and a point, including a route around a place where the unit got stuck.
    Expect "near" where the floors end and "no floor" when the unit starts in the air.
    The process reports a failed request and answers the next one.
    In this process, check that the grid includes the machine's arm only when the level names it."""
    check_tag_references()
    folder, kept = made_up_map("planner-asked")

    def answers(*questions):
        asked = client.Planner(folder, 3, kept)
        try:
            for q in questions:
                n, until = asked.ask(**dict({"structure": 0}, **q)), time.time() + 60.0
                got = asked.got(n)
                while got is None and time.time() < until:
                    time.sleep(0.02)
                    got = asked.got(n)
                yield got
        finally:
            asked.close()
            assert asked.process.wait(20) == 0
    got = list(answers({"at": START, "volume": 1}, {"at": START, "point": WORLD((3.5, -1.5, 0.0))},
                       {"at": START, "point": WORLD((11.5, 0.0, 1.0))}, {"at": WORLD((0.5, 0.0, 9.0)), "volume": 1},
                       {"at": START, "machines": 1}, {"machines": WORLD((6.0, 0.0, 0.0))},
                       {"at": START, "volume": 1, "structure": 0xffff}, {"at": START, "volume": 1}))
    assert [g["end"] for g in got[:4]] == ["there", "there", "near", "no floor"], got
    assert got[0]["to"] == 1 and got[3]["way"] == [] and got[4]["end"] == "failed", got
    assert [m[1:3] for m in got[5]["machines"]] == [[0, 7]], got[5]
    # (between two structures the game has none loaded)
    assert got[6]["end"] == "failed" and got[7]["end"] == "there", got[6:]
    mid = got[1]["way"]
    assert max(math.dist(q[:2], WORLD((2.0, -0.5, 0.0))[:2]) for q in mid) > 1.5, mid         # The route reaches more than 1.5 units from this point. The start alone meets that test.
    path = os.path.join(kept, "3.0.pickle")
    before = os.stat(path).st_mtime_ns
    held = WORLD((1.5, 1.5, 0.0))
    one, = answers({"at": START, "point": WORLD((3.5, -1.5, 0.0)), "held": [held]})
    assert one["end"] == "there" and os.stat(path).st_mtime_ns == before, one
    for number, end in ((7, "there"), (8, "near")):
        with made_up_level(dict(machines={0: (number,)}), 3):
            assert Floors(folder, 3).answer({"at": START, "point": WORLD((11.5, 0.0, 1.0)),
                                             "structure": 0})["end"] == end


@check
def floors_laid_out_ahead():
    """Check that a background process builds each structure's floor grid at most once and only with enough free memory."""
    folder, early = made_up_map("planner-ahead")
    asked, free = None, client.memory_free
    try:
        asked = client.Planner(folder, 3, early)
        assert client.memory_free() > 0.0
        client.memory_free = lambda: client.AHEAD_FREE - 1.0
        asked.ahead([0])
        assert asked.laying is None and not asked.requested_ahead, "laid out ahead with little memory free"
        client.memory_free = lambda: client.AHEAD_FREE + 1.0
        asked.ahead([0])
        first = asked.laying
        asked.ahead([0])
        assert first is not None and first.wait(60) == 0 and asked.laying is first
        asked.ahead([0])
        assert asked.laying is first, "laid out twice"
        with open(Floors(folder, 3, folder).keep(0), "rb") as a, open(os.path.join(early, "3.0.pickle"), "rb") as b:
            assert a.read() == b.read()
        asked.ahead([1])          # (a structure the level does not have: its process fails)
        assert asked.laying is not first and asked.laying.wait(60) != 0
        assert asked.requested_ahead == {0, 1}
        nowhere = client.Planner.__new__(client.Planner)
        nowhere.kept, nowhere.requested_ahead, nowhere.laying = None, set(), None
        nowhere.ahead([0])
        assert nowhere.laying is None, "with no folder to keep them in there is nothing to lay out ahead"
        nowhere.kept, nowhere.laying = early, SimpleNamespace(poll=lambda: None)
        nowhere.ahead([0])
        assert not nowhere.requested_ahead, "a busy planner must leave the new request for later"
    finally:
        client.memory_free = free
        if asked:
            asked.close()
            asked.process.wait(20)


@check
def floors_laid_out_by_another_process():
    """If another process is already building a floor grid, the planner waits for its file and reuses it."""
    folder, early = made_up_map("planner-beside")
    os.makedirs(early)
    plans, structures_built = Floors(folder, 3, early), []
    keep_finished = threading.Event()
    plans.lay = lambda st: structures_built.append(st) or {"floors": {}, "solid": {}, "low": 0.0}
    other = os.path.join(early, "3.7.pickle")
    with open(other + ".lock", "w") as lock:
        fcntl.flock(lock, fcntl.LOCK_EX)
        waits = threading.Thread(target=lambda: (plans.keep(7), keep_finished.set()))
        waits.start()
        time.sleep(0.3)
        assert not keep_finished.is_set() and not structures_built
        with open(other, "wb") as f:
            f.write(b"the other one's")
    waits.join(20)
    assert keep_finished.is_set() and not structures_built, "laid out again beside the process that had just done it"


@check
def planner_whose_run_is_gone():
    """A process that lays floors out ends once the run that began it is gone, and takes its unfinished file with it."""
    folder, early = made_up_map("planner-alone")
    os.makedirs(early)
    part = os.path.join(early, "3.8.pickle")
    with open(part + ".lock", "w") as lock:
        fcntl.flock(lock, fcntl.LOCK_EX)
        run = subprocess.Popen([sys.executable, "-c", "import os, subprocess, sys\np = "
                                 "subprocess.Popen(sys.argv[1:] + ['--run', str(os.getpid())])\n"
                                 "print(p.pid, flush=True)\nsys.stdin.read()",
                                 sys.executable, os.path.join(planner.HERE, "serve.py"), "--lay", "8", "--data", folder,
                                 "--volumes", "3", "--grids", early],
                                stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
        layer = int(run.stdout.readline())
        with open("%s.%d" % (part, layer), "w") as f:
            f.write("unfinished")
        assert os.path.exists("/proc/%d" % layer)
        run.stdin.close()
        run.wait(300)
        until = time.time() + 300.0
        while os.path.exists("%s.%d" % (part, layer)) and time.time() < until:
            time.sleep(0.1)
        assert not os.path.exists("%s.%d" % (part, layer)), "a process that lays floors out outlives its run"


# ---- on floors made by hand


def grid_of(floors, solid=None):
    """A grid of columns that are made by hand, {(x, y): (height, ...)}. Sets menu_fight's movement limits
    for the later levels throughout the process."""
    movement(JUMP, DROP)
    grid = Grid(menu_fight.Mesh())
    grid.mesh.floors, grid.mesh.solid, grid.mesh.low = floors, solid or {}, -20.0
    return grid


def by_hand(grid, boxes=None, doors=()):
    """A level with that same grid for every structure."""
    level = Floors.__new__(Floors)
    level.volumes, level.boxes, level.doors, level.grid = 5, boxes or {}, list(doors), lambda st: grid
    return level


def found_way(grid, start, goal, doors=()):
    """Return the route's grid positions and the world positions of the smoothed route.
    The route must reach a position within 0.5 horizontally and 1.0 vertically of the goal."""
    search = Search(grid, doors)
    found, whole, _ = search.way(start, off_point(grid.point(goal), 0.5))
    assert whole, found
    return [place for place, _ in found], [point for point, _ in search.smooth(found)]


@check
def ways_keep_from_falls_and_climbs():
    """No way along a ledge beside a fall, nor up a rock face, where there is another."""
    grid = grid_of(dict(((x, y), (0.0,)) for x in range(41) for y in range(21) if y < 3 or y > 8 or x < 6 or x > 34))
    found, line = found_way(grid, (2, 1, 0), (38, 1, 0))
    assert max(y for _, y, _ in found) > 9, found
    assert len(line) < len(found) / 3 and max(q[1] for q in line) > 9 * 0.2, line
    # a rise of 0.28 for each step along it, and a gentle one beside it
    grid = grid_of(dict(((x, y), (0.28 * max(0, min(x - 10, 10)) if y < 6 else 0.1 * max(0, min(x - 10, 28)),))
                        for x in range(41) for y in range(21)))
    found, _ = found_way(grid, (2, 1, 0), (38, 12, 0))
    assert all(y >= 6 for x, y, _ in found if 13 <= x <= 20), found


@check
def ways_round_shut_doors():
    """A door that nothing opens, across the straight way: round its end, and no straight line through it; and only in
    the structures it stands in."""
    grid = grid_of(dict(((x, y), (0.0,)) for x in range(41) for y in range(21)))
    a, b, corner = (2, 1, 0), (38, 1, 0), grid.point((20, 0, 0))
    door = level_box((corner[0], corner[1], -0.2), (0.3, 2.4, 2.0))
    found, line = found_way(grid, a, b, [door])
    assert all(y > 13 for x, y, _ in found if x in (20, 21)) and len(line) > 2, (found, line)
    for p, q in zip(line, line[1:]):
        for k in range(41):
            assert not within([p[m] + (q[m] - p[m]) * k / 40.0 for m in range(3)], [door], 0.05), (p, q)
    assert max(y for _, y, _ in found_way(grid, a, b)[0]) < 6
    level = by_hand(grid, doors=[(door, 0b10)])
    far = [max(p[1] for p in level.answer({"at": grid.point(a), "point": grid.point(b), "structure": st})["way"])
           for st in (0, 1, 2)]
    assert far[0] < 6 * 0.2 and far[2] < 6 * 0.2 and far[1] > 13 * 0.2, far
    # as the planner finds one among a level's machines
    ends = [tuple(low + size * up for low, size, up in zip(door.corner, door.extent, corner))
            for corner in ((0, 0, 0), (1, 1, 1))]
    level.memory = argparse.Namespace(
        machines=lambda: [(0, -1, ends[0], 0.0, 1)], looks_shut=lambda i: True, shape=lambda i: [(ends, None)],
        machine_at=lambda i: 0x1000, stands_in=lambda at: 0b10)
    (own, where), = level.shut_doors()
    assert where == 0b10 and found_way(grid, a, b, [own])[0] == found, own
    # The structures a machine stands in: those of its mask where its policy is 2, else the one it was made for, or
    # all of them where that is -1.
    for mask, origin, policy, where in ((2, 0, 2, 2), (1, 1, 2, 1), (2, 3, 0, 8), (0, -1, 0, 0xffff), (0, 0, 1, 1)):
        memory = argparse.Namespace(get=lambda at, form: ({0x26: mask, 0x2c: origin, 0x30: policy}[at - 0x1000],))
        assert MapFile.stands_in(memory, 0x1000) == where, (mask, origin, policy)


@check
def ways_that_drop():
    """Check how a limit on drop height changes the route.
    With the default drop limit of 8.0 the planner takes the shorter route over the edge.
    With a maximum drop of 1.5 it takes the stairs. If there are no stairs, it reports "near"."""
    def deepest(got):
        return max([a[2] - b[2] for a, b in zip(got["way"], got["way"][1:]) if b[3] == "drop"], default=0.0)
    floors = dict(((x, y), (3.0,)) for x in range(20) for y in range(12))
    floors.update(((x, y), (0.0,)) for x in range(20, 40) for y in range(12))
    q = {"at": (1.1, 0.5, 3.0), "point": (7.1, 0.5, 0.0), "structure": 0}
    for stair in (True, False):
        if stair:                           # (0.1 a step, along the far side)
            floors.update(((x, y), (max(0.0, 3.0 - 0.1 * (x - 5)),)) for x in range(5, 40) for y in range(12, 16))
            floors.update(((x, y), (3.0,)) for x in range(5) for y in range(12, 16))
        else:
            floors = {c: h for c, h in floors.items() if c[1] < 12}
        level = by_hand(grid_of(floors))
        got, kept = level.answer(q), level.answer(dict(q, most_drop=1.5))
        assert got["end"] == "there" and deepest(got) == 3.0, got
        assert kept["end"] == ("there" if stair else "near") and deepest(kept) <= 1.5, kept


@check
def ways_no_longer_than():
    """The search gives up where the cost so far plus the distance left exceeds the limit, whether the goal can be
    stood at or not. The answer is then "near". A way within the limit is found all the same."""
    grid = grid_of(dict(((x, y), (0.0,)) for x in range(200) for y in range(200) if x != 60 or y > 150))
    level, looked = by_hand(grid), []
    steps = grid.steps
    grid.steps = lambda place: looked.append(place) or steps(place)
    q = {"at": grid.point((50, 5, 0)), "point": grid.point((55, 5, 0)), "near": 0.15, "structure": 0}
    assert level.answer(dict(q, most_cost=20.0))["end"] == "there"
    round_the_wall, in_the_wall = dict(q, point=grid.point((66, 5, 0))), dict(q, point=(12.1, 1.1, 0.0))
    assert level.answer(round_the_wall)["end"] == "there"
    for question in (round_the_wall, in_the_wall):
        del looked[:]
        assert level.answer(dict(question, most_cost=6.0))["end"] == "near" and len(looked) < 4000, len(looked)


@check
def columns_and_switches():
    """Check that a column that carries the unit upwards joins two floors, and in which order goals are tried.
    A switch is a volume at which the game changes to another structure. Where no floor of the structure is near the
    volume asked for, try the switches first and the volume if those lead nowhere. Where a floor is near it, try the
    volume first. A way that ends just short of it ends the search."""
    floors = dict(((x, y), (0.0,)) for x in range(20) for y in range(12))
    # (3.0 above the first one's far end)
    floors.update(((x, y), (3.0,)) for x in range(22, 40) for y in range(12))
    grid = grid_of(floors)
    level, at, to, low, high = by_hand(grid), *(grid.point(p) for p in ((2, 2, 0), (36, 9, 0), (17, 6, 0), (24, 6, 0)))
    lift = Search(grid)
    lift.add_lift(low, high)
    # Seven columns from the lift costs extra. One more step sideways is outside the radius.
    assert lift.worse[10, 6, 0] == 2.0 and (10, 7, 0) not in lift.worse and (17, 6, 0) not in lift.worse
    assert lift.carried == {(17, 6, 0): [((24, 6, 0), 3.0, "carried")]}
    q = {"at": at, "point": to, "structure": 0}
    with made_up_level({}, 5):
        assert level.answer(q)["end"] == "near", level.answer(q)
    with made_up_level(dict(carried={0: ((low, high),)}), 5):
        got = level.answer(q)
        up = [i for i, p in enumerate(got["way"]) if p[3] == "carried"]
        assert got["end"] == "there" and len(up) == 1 and math.dist(got["way"][up[0]][:3], high) < 0.3, got
        assert math.dist(got["way"][up[0] - 1][:3], low) < 0.5, got
        assert level.answer(dict(q, structure=1))["end"] == "near"

    def volume(x, y, z):
        return level_box((x, y, z), (0.8, 0.8, 1.0))
    level.boxes, asked, search = {1: volume(300.0, 0.0, 0.0), 2: volume(3.0, 1.0, -0.2), 3: volume(200.0, 0.0, 0.0),
                                  4: volume(3.0, 1.0, 1.5)}, [], level.search

    def noted(grid, q):
        """Return the level's own search, made to note in asked each volume that a way is sought to.
        It tells the volume by its distance from the start."""
        got = search(grid, q)
        way = got.way
        got.way = lambda start, left: asked.append(next(n for n, b in level.boxes.items()
                                                        if left(at) == off_box(b)(at))) or way(start, left)
        return got
    level.search = noted
    with made_up_level({}, 5):
        for goal, switches, end, order in ((1, (2,), ("switch", 2), [2]), (1, (3, 2), ("switch", 2), [3, 2]),
                                           (1, (3,), ("near", 1), [3, 1]), (2, (3,), ("there", 2), [2]),
                                           (4, (2,), ("near", 4), [4])):
            del asked[:]
            got = level.answer({"at": at, "volume": goal, "switches": switches, "structure": 0})
            assert (got["end"], got["to"]) == end and asked == order, (goal, switches, got["end"], got.get("to"), asked)


@check
def footing_by_the_ground():
    """Check which steps the driver allows by the planner's map of the ground round the unit. It allows none toward the
    fall at the floor's end or along its brink. It allows any other, and one up to a wall. Grid.deep, the search's
    own score of a fall, counts a column without a floor, but not one with a wall in it."""
    floors = dict(((x, y), (0.0,)) for x in range(20) for y in range(12) if x != 5)
    floors.update(((x, y), (3.0,)) for x in range(22, 40) for y in range(12))
    grid = grid_of(floors)
    assert grid.deep((9, 6, 0)) > 0
    grid.falls.clear()
    grid.mesh.solid = dict(((5, y), grid.mesh.layers(0.0, 2.0)) for y in range(12))
    assert grid.deep((9, 6, 0)) == 0
    level = by_hand(grid)
    d, _, _ = a_driver()
    here, wall = grid.point((16, 6, 0)), grid.point((9, 6, 0))

    def ground(at):
        return level.answer({"ground": at, "structure": 0})["ground"]
    d.s.update(ground=ground(here), trail=[(here[0] + 0.4, here[1], 0.0)], later=5, goal=0)
    with made_up_level(dict(goals=("up",)), 5):
        assert [d.later_footing(here, math.radians(a), 0.6) for a in (0, 180)] == [False, True], d.s["ground"]
        assert d.later_footing(wall, math.pi, 1.5) and not d.later_footing(wall, 0.0, 2.2)
        assert not d.later_footing(grid.point((18, 6, 0)), math.pi / 2, 0.6)
        # a gap of 0.4 is a curb's and no fall, one of 0.6 is
        for gone, ok in ((12,), True), ((12, 13), True), ((12, 13, 14), False):
            grid.mesh.floors = dict((c, h) for c, h in floors.items() if c[0] not in gone)
            d.s["ground"] = ground(wall)
            assert d.later_footing(wall, 0.0, 0.6) == ok, (gone, d.s["ground"])
        grid.mesh.floors = floors
        d.s["ground"] = ground(here)
        # not told yet, at another height: only toward where the unit has stood
        up = here[:2] + (1.5,)
        d.s["trail"].append((up[0] + 0.4, up[1], 1.5))
        assert [d.later_footing(up, math.radians(a), 0.6) for a in (0, 180)] == [True, False]


# ---- what a structure's floors are laid out in


@check
def region_of_a_structure():
    """Check how the planner chooses the bounds of a structure's floor grid.
    It uses only volumes unattached to objects. If the level supplies a list for the structure, it uses
    only those on the list. Otherwise it narrows the grid only if at least three of their centers lie
    inside the structure and their bounds give a smaller grid."""
    at = [(10.0 * i, 0.0, 0.0) for i in range(6)] + [(900.0 + 10.0 * i, 40.0, 700.0)
                                                     for i in range(6)] + [(20.0, 0.0, 400.0)]
    level = by_hand(None, dict((i, level_box(p, (2.0, 2.0, 2.0))) for i, p in enumerate(at)))
    level.memory = argparse.Namespace(carrier=lambda i: 4 if i == 12 else -1)       # (the last one hangs on an object)
    inside = (-20.0, 80.0, -9.0, 9.0, -5.0, 9.0)

    def round_them(x0, x1, y0, y1, z0, z1):
        return (x0 - MARGIN, x1 + MARGIN, y0 - MARGIN, y1 + MARGIN, z0 - UNDER, z1 + OVER)
    whole = round_them(0.0, 952.0, 0.0, 42.0, 0.0, 702.0)
    assert level.region(1) == whole and level.region(1, inside) == round_them(0.0, 52.0, 0.0, 2.0, 0.0, 2.0)
    assert level.region(1, (-20.0, 15.0, -9.0, 9.0, -5.0, 9.0)) == whole and \
            level.region(1, (-20.0, 2000.0, -9.0, 99.0, -5.0, 999.0)) == whole
    with made_up_level(dict(near={1: (6, 7)}), 5):
        assert level.region(1, inside) == round_them(900.0, 912.0, 40.0, 42.0, 700.0, 702.0)


def check_deep_floor():
    """Check that a floor below the mesh's lowest layer keeps its world height and a matching solid layer."""
    z = menu_fight.LAYER_ORIGIN - 2.0
    part = Region(None, Frame((0.0, 0.0, 0.0), 0.0), (-1.0, 3.0, -1.0, 3.0, z - 1.0, z + 1.0))
    part.PARTS = 1
    square = ([(0, 0, 0), (1, 0, 0), (1, 1, 0), (0, 1, 0)], AXES[2])
    matrix = (2.0,) + AXES[1] + (-1.0, 0.0, 0.0) + AXES[2] + (2.0, 0.0, z)
    part.share([([square], matrix)])
    assert part.floors[0, 0] == [z] and part.low < z
    assert part.solid[0, 0] == 1 << menu_fight.mesh_layer_number(z, part.low)


@check
def surfaces_in_a_region():
    """Check that the planner finds the bounds of the structure's surfaces after applying their transformations.
    It passes those bounds to the region function, clips an oversized surface and restores a deep floor's height."""
    check_deep_floor()
    square = ([[0.0, 0.0, 0.0], [4.0, 0.0, 0.0], [4.0, 4.0, 1.0], [0.0, 4.0, 1.0]], [0.0, 0.0, 1.0])
    seen = []

    def region(extent):
        seen.append(extent)
        return (0.0,) * 6
    part = Region.__new__(Region)
    part.frame, part.region, part.more, part.floors, part.low = Frame((0.0, 0.0, 0.0), 0.0), region, [], {}, 0.0
    part.PARTS = 0          # (no worker processes: this check looks at the bounds only, not at the floors)
    # (one as it is, one twice as large and moved)
    part.share([([square], None), ([square], (2.0,) + AXES[0] + AXES[1] + AXES[2] + (100.0, -50.0, 7.0))])
    assert [round(v, 6) for v in seen[0]] == [0.0, 108.0, -50.0, 4.0, 0.0, 9.0], seen
    part.region = (-1.0, 1.0, -1.0, 1.0, -1.0, 1.0)
    cut = part.cropped([[-900.0, -900.0, 0.0], [900.0, -900.0, 0.0], [900.0, 900.0, 0.0], [-900.0, 900.0, 0.0]])
    assert sorted(tuple(round(x, 6) for x in c) for c in cut) == [(-1.0, -1.0, 0.0), (-1.0, 1.0, 0.0), (1.0, -1.0, 0.0),
                                                                  (1.0, 1.0, 0.0)], cut
