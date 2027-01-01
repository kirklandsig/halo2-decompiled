"""Test route planning, visibility and way file checks.

Start with plan_process for requests to plan.py. PLAN_STAND_IN supplies its floor and movement rules.
Start with plan_carried for moving floors and walls, and way_file_check for checks on saved routes."""

import json
import math
import os
import struct
import subprocess
import sys
from types import SimpleNamespace

from winplay import carriers, geometry
from winplay.memory import TAG_DEFINITION, TAG_ENTRY_SIZE
from winplay.paths import PLAY
from winplay.planning import surfaces, way_check
from winplay.planning.search import Planner
from winplay.tests.support import HERE, check, scratch_folder
from winplay.tests.worlds import volume_box


PLAN_STAND_IN = """import math, struct
CELL = 0.5
def flat(a, b): return math.hypot(a[0] - b[0], a[1] - b[1])
SECTIONS = SECTION_SIZE = SECTION_MESH = INSTANCES = INSTANCE_SIZE = INSTANCE_SECTION = 0
class Mesh:
    # a floor of 20 by 20 cells at height 0, a gap at column 10 but for its last cell; one far surface
    def __init__(self): self.floors, self.solid, self.low = {}, {}, 0.0
    @staticmethod
    def polygons(memory, mesh):
        square = lambda x, y, n, z: ([[x, y, z], [x + n, y, z], [x + n, y + n, z], [x, y + n, z]], [0.0, 0.0, 1.0])
        return [square(x * CELL, y * CELL, CELL, 0.0) for x in range(20) for y in range(20) if x != 10 or y == 19] + [
            square(-1e6, -1e6, 2e6, -50.0)]
    def lay(self, polygons, matrix):
        for corners, normal in polygons:
            x, y = min(c[0] for c in corners), min(c[1] for c in corners)
            assert max(c[0] for c in corners) - x < 100.0, "a surface not cut to the part laid out"
            self.floors[(int(x / CELL + 0.5), int(y / CELL + 0.5))] = [corners[0][2]]
    def stand(self): pass
    @staticmethod
    def where(memory): return (1,) if memory.pointer("g_structure_collision_bsp") else None
class Ways:
    def __init__(self, mesh): self.mesh, self.worse, self.held = mesh, {}, []
    def height(self, p): return self.mesh.floors[p[:2]][p[2]]
    def point(self, p): return ((p[0] + 0.5) * CELL, (p[1] + 0.5) * CELL, self.height(p))
    def place(self, q, reach=4):
        c = (int(q[0] // CELL), int(q[1] // CELL))
        return c + (0,) if c in self.mesh.floors else None
    def edge(self, p): return 0
    def steps(self, p):
        return [((p[0] + a, p[1] + b, 0), math.hypot(a, b) * CELL, "walk") for a in (-1, 0, 1) for b in (-1, 0, 1)
                if (a or b) and (p[0] + a, p[1] + b) in self.mesh.floors and (p[0] + a, p[1]) in self.mesh.floors
                and (p[0], p[1] + b) in self.mesh.floors]
    def straight(self, a, b):
        return all((int(a[0] + (b[0] - a[0]) * i / 40.0 + 0.5), int(a[1] + (b[1] - a[1]) * i / 40.0 + 0.5))
                   in self.mesh.floors for i in range(41))
    def blocked(self, q, by=4.0, reach=1): self.worse[self.place(q)] = by
"""


@check
def plan_process():
    """Run plan.py as a process, with PLAN_STAND_IN in place of port/online's classes, and check its answers.
    The routes asked for lead round a gap into a box, to a place, to one that cannot be reached, round a place that
    held the unit, and onto a saved route ("via"). With "near", the route ends as near as can be to the place that
    cannot be reached. With no level loaded there is no route. The last requests ask what can be seen."""
    with scratch_folder(prefix="winplay-plan-") as folder:
        source = os.path.join(folder, "stand_in.py")
        with open(source, "w") as f:
            f.write(PLAN_STAND_IN)
        position, forward, up = volume_box([8.0, 2.0, 0.5], 0.0, [2.0, 2.0, 2.0])
        box = {"position": position, "forward": forward, "up": up, "extents": [2.0, 2.0, 2.0]}
        asked = [{"id": 1, "from": [2.25, 2.25, 0.5], "box": box}, {"id": 2, "from": [2.25, 2.25, 0.5], "to": [4.25, 2.25, 0.5]},
                 {"id": 3, "from": [2.25, 2.25, 0.5], "to": [40.0, 2.25, 0.5]},
                 {"id": 4, "from": [2.25, 2.25, 0.5], "to": [4.25, 2.25, 0.5], "blocked": [[3.25, 2.25, 0.5]]},
                 {"id": 5, "from": [2.25, 2.25, 0.5], "box": dict(box, position=[box["position"][0] + 40.0] + box["position"][1:]),
                  "via": [[2.75, 2.25, 0.5], [3.75, 4.25, 0.5], [4.25, 4.25, 3.0], [30.0, 4.0, 0.5]]}]

        def plans(loaded, requests):
            # A file as the run's memory. The word at 8 (the symbol's address 4 plus "moved") says whether a level is loaded.
            with open(os.path.join(folder, "memory"), "wb+") as held_memory:
                held_memory.write(struct.pack("<3I", 0, 0, loaded))
                held_memory.flush()
                text = "".join(json.dumps(x) + "\n" for x in [
                    {"file": held_memory.fileno(), "moved": 4, "symbols": {"g_structure_collision_bsp": 4, "g_loaded_level_section": 0}}] + requests)
                done = subprocess.run([sys.executable, os.path.join(HERE, "plan.py"), source], input=text, text=True,
                                      capture_output=True, timeout=120, pass_fds=(held_memory.fileno(),),
                                      env=dict(os.environ, PYTHONDONTWRITEBYTECODE="1"))
            assert done.returncode == 0, done.stderr
            return [json.loads(l) for l in done.stdout.splitlines()]
        into_box, direct, unreachable, detour, via = plans(1, asked)
        assert into_box["whole"] and into_box["length"] > 15.0 and any(q[1] > 9.0 for q in into_box["way"]) and \
            geometry.volume_inside(into_box["way"][-1][:3], position, forward, up, [2.0, 2.0, 2.0])[0] and \
            all(abs(q[2] - 0.5) < 0.01 for q in into_box["way"]), into_box
        assert direct["whole"] and direct["length"] == 2.0 and len(direct["way"]) == 1, direct
        assert unreachable["way"] is None and unreachable["why"] == "no floor at the place", unreachable
        assert detour["whole"] and detour["length"] > 2.0 and len(detour["way"]) > 1, detour
        # (the way's third place has no floor at its height, its fourth none at all)
        assert via["whole"] and via["via"] == 1 and geometry.flat(via["way"][-1], [3.75, 4.25]) < 0.3, via
        # Retry the destination that has no floor. With "near", the planner returns a route to the nearest reachable place.
        # The start is 37.75 from the destination, so the route has to end nearer than that.
        nearest = plans(1, [dict(asked[2], near=True)])[0]
        assert nearest["way"] and not nearest["whole"] and nearest["why"] == "no floor at the place" and nearest["left"] == round(
            geometry.flat(nearest["way"][-1], asked[2]["to"]), 2) and nearest["left"] < 37.75, nearest
        none = plans(0, asked[:1])[0]
        assert none["way"] is None and "no collision mesh" in none["why"], none
        # what can be seen: through the floor, through its gap, over it, and from an eye far from the first
        look = [{"id": 7, "eye": [2.25, 2.25, 1.0], "at": [[2.75, 2.25, -1.0], [4.0, 2.25, 1.0], [2.25, 2.25, 0.1]]},
                {"id": 8, "eye": [5.25, 2.25, 1.0], "at": [[5.25, 2.3, -1.0], [4.0, 2.25, -1.0]]},
                {"id": 9, "eye": [-9.0, 2.25, 1.0], "at": [[-8.0, 2.25, -1.0]]}]
        floor, gap, distant = plans(1, look)
        assert floor["sees"] == [False, True, True] and gap["sees"] == [True, False] and distant["sees"] == [True], (
            floor, gap, distant)
        assert plans(0, look[:1])[0]["sees"] is None
    return "a way of %.1f into the box, %.1f round the place that held the unit" % (into_box["length"], detour["length"])


@check
def search_no_goals():
    """With no goal cell, return a route to the visited point with the smallest horizontal distance
    to the requested center plus twice the height difference."""
    planner = Planner(None, None)
    points = [(0, 0, 0), (1, 0, 0), (2, 0, 2)]
    planner.ways = SimpleNamespace(point=points.__getitem__, edge=lambda i: 0, worse={},
                                   steps=lambda i: [(i + 1, 1.0, "walk")] if i < 2 else [])
    assert planner.search(0, [], (2, 0, 0), []) == ([(0, None), (1, "walk")], False)
    assert planner.search(0, [1, 2], (2, 0, 0), []) == ([(0, None), (1, "walk")], True)


class CarrierMemory:
    """What the planner reads of an object THING (definition 5) whose model has a floor on node 0 and a wall on node 1, which is
    turned a quarter to the left; both nodes are AT one place. BARE is an object with no collision model."""
    MATRIX_OFFSET = 0x200
    TAGS, THING, DEFINITION, MODEL, SHAPE = 0x100000, 0x200000, 0x300000, 0x400000, 0x500000
    REGIONS, LOOKS, MESHES, BARE, NO_MODEL = 0x600000, 0x610000, 0x620000, 0x700000, 0x710000

    def __init__(self, at):
        self.at, self.reads = at, 0
        self.known = {self.THING: ("<I", 0xe0000005), self.BARE: ("<I", 0xe0000008),
                      self.THING + carriers.CARRIER_MATRICES: ("<h", self.MATRIX_OFFSET),
                      self.BARE + carriers.CARRIER_MATRICES: ("<h", self.MATRIX_OFFSET),
                      self.DEFINITION + carriers.CARRIER_MODEL: ("<I", 0xe0000006),
                      self.NO_MODEL + carriers.CARRIER_MODEL: ("<I", 0xffffffff),
                      self.SHAPE + surfaces.SHAPE_REGIONS_AT: ("<iI", 1, self.REGIONS),
                      self.REGIONS + surfaces.SHAPE_LOOKS_AT: ("<iI", 2, self.LOOKS),
                      self.LOOKS + surfaces.SHAPE_MESHES_AT: ("<iI", 2, self.MESHES),
                      self.MESHES: ("<h", 0), self.MESHES + surfaces.SHAPE_MESH_BYTES: ("<h", 1)}
        for index, where in ((5, self.DEFINITION), (6, self.MODEL), (7, self.SHAPE), (8, self.NO_MODEL)):
            self.known[self.TAGS + TAG_ENTRY_SIZE * index + TAG_DEFINITION] = ("<I", where)

    def bytes(self, address, size):
        if address == self.MODEL:
            self.reads += 1
            invalid_shape, valid_shape = 10, 13  # word offsets of the two group and handle pairs
            model = [0] * (surfaces.SHAPE_IN // 4)
            model[invalid_shape:invalid_shape + 2] = [surfaces.SHAPE_GROUP, 0xffffffff]
            model[valid_shape:valid_shape + 2] = [surfaces.SHAPE_GROUP, 0xe0000007]
            return struct.pack("<%dI" % len(model), *model)
        words = self.known.get(address)
        for node, turned in ((0, (1, 0, 0, 0, 1, 0)), (1, (0, 1, 0, -1, 0, 0))):
            if address == self.THING + self.MATRIX_OFFSET + carriers.CARRIER_MATRIX_SIZE * node:
                words = ("<13f", 1.0) + turned + (0, 0, 1) + tuple(self.at)
        raw = struct.pack(*words) if words else None
        return raw if raw is not None and len(raw) == size else None

    def get(self, address, form):
        raw = self.bytes(address, struct.calcsize(form))
        return None if raw is None else struct.unpack(form, raw)

    def word(self, address):
        got = self.get(address, "<I")
        return got[0] if got else 0


class CarrierMesh:
    """Mesh 0 a floor 4 by 4, mesh 1 a wall across its node's x, 1 ahead."""
    @staticmethod
    def polygons(held_memory, mesh):
        if mesh == CarrierMemory.MESHES + surfaces.SHAPE_POLYGONS_AT:
            return [([[-2, -2, 0], [2, -2, 0], [2, 2, 0], [-2, 2, 0]], [0, 0, 1])]
        return [([[1, -2, 0], [1, 2, 0], [1, 2, 3], [1, -2, 3]], [1, 0, 0])]


def carrier_planner(at):
    """A planner over that memory: (itself, the memory, the object and its tags as a question names them, the bare one)."""
    memory = CarrierMemory(at)
    p = Planner(type("Source", (), {"Mesh": CarrierMesh}), memory)
    p.level, p.round_eye = lambda: None, lambda eye: []
    return p, memory, [memory.THING, memory.TAGS], [memory.BARE, memory.TAGS]


CARRIER_ASK = {"id": 1, "eye": [10.0, -1.0, 1.0], "at": [[10.0, 3.0, 1.0], [10.0, 0.5, 1.0], [10.0, -1.0, -2.0]]}


@check
def plan_carried():
    """The surfaces of an object that moves, in plan.py: read once from its model's collision meshes, each placed where its
    node's matrix is at the moment of the question. A wall of the object is between two places while it stands there and not
    once the object has gone on, nor for a question that does not name it; an object with no collision model has none."""
    at = [10.0, 0.0, 0.0]
    p, memory, on, bare = carrier_planner(at)

    def sees(**more):
        return p.answer(dict(CARRIER_ASK, **more))["sees"]
    # (node 1 is turned a quarter to the left: its wall lies across the world's y, at 1; the floor hides what is under it)
    assert sees(on=on) == [False, True, False] == sees(on=[bare, on]) and sees() == sees(on=bare) == [True] * 3, sees(on=on)
    at[0] = 30.0
    assert sees(on=on) == [True] * 3 and memory.reads == 1, memory.reads
    return "a wall of it between two places where it stands, gone with it; its 2 meshes read once"


@check
def plan_carried_floor():
    """The floor of an object that moves calls for a new layout where it stands, and again once it has moved far enough;
    also with several objects named at once, one of them with no collision model."""
    at = [30.0, 0.0, 0.0]
    p, _, on, bare = carrier_planner(at)
    p.lots, p.ways = [], "laid out"
    p.ride(None)
    assert p.ways == "laid out" and p.riding == []
    p.ride(on)
    low, high = p.riding[0][2]
    assert p.ways is None and len(p.riding) == 2 and low == [28.0, -2.0, 0.0] and high == [32.0, 2.0, 0.0], p.riding
    for step, anew in ((0.04, False), (0.5, True)):
        p.ways, at[0] = "laid out", at[0] + step
        p.ride(on)
        assert (p.ways is None) == anew, (step, p.ways)
    p.ride([bare, on])
    assert len(p.riding) == 2, p.riding
    p.ways = "laid out"
    p.ride(None)
    assert p.ways is None and not p.riding
    return "laid out where it stands, and anew 0.5 further on"


@check
def way_file_check():
    """Check the parts of plan.py --check, which tests a way file with no game running. No level is read here.
    failed_legs() gives the numbers of the legs a planner finds no way for, or only one much longer.
    world_ways() turns the places from the file's own frame to the world's.
    passed_by() gives the weapons lying within NEAR_WAY of a way, each at the leg that passes nearest. One within
    TAKEN_WITHIN is near enough for its rounds.
    off_floor() reports places where at least one of five vertical probes misses a collision surface.
    True means the center probe hits and a side probe misses. False means the center probe misses."""
    asked = []

    def answer(req):
        asked.append(req)
        a, b = req["from"], req["to"]
        shut = a[0] < 5.0 < b[0]
        long = b[1] > 3.0
        return {"whole": not shut, "length": (9.0 if long else 1.0) * math.dist(a, b)}
    places = [[0.0, 0.0, 0.0], [4.0, 0.0, 0.0], [8.0, 0.0, 0.0], [8.0, 2.0, 0.0], [8.0, 6.0, 0.0]]
    assert way_check.failed_legs(answer, places) == [2, 4]
    assert len(asked) == 4 and all(q["margins"] == [way_check.LEG_ROOM] for q in asked)
    ways = {"start": [10.0, 20.0, 1.0, 90.0], "ways": {7: places, 9: [[0.0, 9.0, 0.0], [4.0, 9.0, 0.0]]}}
    world = way_check.world_ways(ways)
    assert max(abs(p - q) for p, q in zip(world[7][2], [10.0, 28.0, 1.0], strict=True)) < 1e-6, world[7]
    lying = [(2, 72, (4.0, 0.5, -0.3)), (4, 20, (8.6, 3.0, -0.3)), (6, 8, (2.0, 7.0, -0.3)), (7, 32, (30.0, 30.0, 0.0))]
    assert way_check.passed_by({7: places[:1]}, lying) == []
    got = way_check.passed_by(ways["ways"], lying)
    assert [(v, k, round(d, 2), one[0]) for v, k, d, one in got] == [(7, 1, 0.58, 2), (7, 4, 0.67, 4), (9, 1, 2.02, 6)], got
    assert got[0][2] < way_check.TAKEN_WITHIN < got[1][2]
    # A 4 by 2 floor in two halves. The first three places are 0.35 above its plane, in the middle and 0.1 on
    # either side of the edge. The fourth is 3 above the floor.
    floors = [surfaces.surface_of([[x, 0.0, 0.0], [x + 2.0, 0.0, 0.0], [x + 2.0, 2.0, 0.0], [x, 2.0, 0.0]])
              for x in (0.0, 2.0)]
    stand = [[2.0, 1.0, 0.35], [3.9, 1.0, 0.35], [4.1, 1.0, 0.35], [1.0, 1.0, 3.0]]
    assert way_check.off_floor(floors, stand) == [(2, True), (3, False), (4, False)], way_check.off_floor(floors, stand)
    return "4 legs, 2 told; 3 weapons of 4 by a way, one near enough; 3 places of 4 at or past a floor's edge"


@check
def way_file_of_a_made_up_level():
    """plan.py --check as a person calls it, on the made-up map of port/play's tests (MadeUpMap): a floor with a wall across
    it that ends at y = 1, and a weapon at (3, -1). A way round the wall's end can be walked; back through it, it cannot."""
    write_map = "import sys; sys.path.insert(0, %r); from tests.worlds import MadeUpMap; " \
        "open(sys.argv[1], 'wb').write(MadeUpMap().data)" % PLAY
    with scratch_folder() as folder:
        os.mkdir(os.path.join(folder, "maps"))
        subprocess.run([sys.executable, "-B", "-c", write_map, os.path.join(folder, "maps", "made-up")], check=True)
        way_file = os.path.join(folder, "way.txt")
        with open(way_file, "w") as f:
            f.write("level 3\nstart 10 20 5 90\n"
                    "way 1  0.5 -1.5 0.35  0.5 1.5 0.35  3.5 1.5 0.35  3.5 -1.5 0.35  0.5 -1.5 0.35\n"
                    "way 2  0.5 -1.5 0.35  0.5 1.5 0.35\n")
        p = subprocess.run([sys.executable, "-B", os.path.join(HERE, "plan.py"), "--check", way_file, "--data", folder],
                           capture_output=True, text=True)
    assert p.returncode == 0, p.stderr
    lines = p.stdout.splitlines()
    assert any(line.startswith("way to volume 2: 1 leg,") for line in lines), lines
    assert lines[0] == "way to volume 1: 4 legs, on structure 0; no way over the level's own floors for leg 4", lines
    assert [line.split(": ")[1] for line in lines if line.startswith("a weapon ")] == [
        "leg 3 of the way to 1 passes 0.52 from it, near enough for its rounds"], lines
    return "4 legs, the one through the wall told; a weapon beside the third"


@check
def plan_rotated_bounds():
    """Check that bounds uses all corners of the local box when it rotates the box.
    The corner (2, 1, 0) gives the highest world y coordinate even though the triangle has no vertex there."""
    points = [[0, 0, 0], [2, 0, 0], [0, 1, 0]]
    polygons = [(points, [0, 0, 1])]
    local = ([0, 0, 0], [2, 1, 0])
    assert surfaces.surface_of(points)[:2] == surfaces.bounds(polygons, None) == local
    assert surfaces.bounds_of_points(iter(points)) == local
    assert surfaces.surface_of([]) is None
    try:
        surfaces.bounds([], None)
    except ValueError:
        pass
    else:
        raise AssertionError("an empty mesh has no bounds")
    matrix = [5, 0.6, 0.8, 0, -0.8, 0.6, 0, 0, 0, 1, 1, 2, 3]
    assert surfaces.bounds(polygons, matrix) == ([-3, 2, 3], [7, 13, 3])


@check
def plan_transformed_face():
    """Turn a wall a quarter turn. Only its vertices get the scale and translation."""
    points = [[0, 0, 0], [0, 1, 0], [0, 0, 1]]
    assert surfaces.moved(points, None) is points
    matrix = [2, 0, 1, 0, -1, 0, 0, 0, 0, 1, 5, 6, 7]
    polygons = [(points, [1, 0, 0])]
    laid = []
    mesh = SimpleNamespace(lay=lambda faces, transform: laid.extend(faces), stand=lambda: None)
    planner = Planner(SimpleNamespace(Mesh=lambda: mesh, Ways=lambda mesh: mesh), None)
    planner.lots = [(polygons, matrix, surfaces.bounds(polygons, matrix))]
    planner.part([0, 0, 0], [10, 10, 10])
    assert laid == [([[5, 6, 7], [3, 6, 7], [5, 6, 9]], [0, 1, 0])], laid
