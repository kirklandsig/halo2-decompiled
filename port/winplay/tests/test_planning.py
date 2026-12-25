"""port/winplay/tests/test_planning.py: plan.py as a process, the surfaces of an object that moves, and the check of a way file."""

import json
import math
import os
import struct
import subprocess
import sys

from winplay import carriers, geometry
from winplay.planning import surfaces, way_check
from winplay.planning.search import Planner
from winplay.tests.support import HERE, check, scratch_folder
from winplay.tests.worlds import volume_box


PLAN_STAND_IN = """import math, struct
CELL = 0.5
def flat(a, b): return math.hypot(a[0] - b[0], a[1] - b[1])
SECTIONS = SECTION_SIZE = SECTION_MESH = INSTANCES = INSTANCE_SIZE = INSTANCE_SECTION = 0
class Mesh:
    # a floor of 20 by 20 cells at height 0, a wall at column 10 but for its last cell; one far surface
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
    """plan.py as a process, against a stand-in for port/online's classes: a way round a wall into a box, to a place, as near
    as can be to one that cannot be reached, round a place that held the unit, and no way with no level loaded; and what can
    be seen."""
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
            # a file as the run's memory: the word at 8 says whether a level is loaded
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
        a, b, c, d, e = plans(1, asked)
        assert a["whole"] and a["length"] > 15.0 and any(q[1] > 9.0 for q in a["way"]) and \
            geometry.volume_inside(a["way"][-1][:3], position, forward, up, [2.0, 2.0, 2.0])[0] and \
            all(abs(q[2] - 0.5) < 0.01 for q in a["way"]), a
        assert b["whole"] and b["length"] == 2.0 and len(b["way"]) == 1, b
        assert c["way"] is None and c["why"] == "no floor at the place", c
        assert d["whole"] and d["length"] > 2.0 and len(d["way"]) > 1, d
        # (the way's third place has no floor at its height, its fourth none at all)
        assert e["whole"] and e["via"] == 1 and geometry.flat(e["way"][-1], [3.75, 4.25]) < 0.3, e
        # the same with "near": to the reachable place nearest to it
        c = plans(1, [dict(asked[2], near=True)])[0]
        assert c["way"] and not c["whole"] and c["why"] == "no floor at the place" and c["left"] == round(
            geometry.flat(c["way"][-1], asked[2]["to"]), 2) and c["left"] < 37.75, c
        none = plans(0, asked[:1])[0]
        assert none["way"] is None and "no collision mesh" in none["why"], none
        # what can be seen: through the floor, through its gap, over it, and from an eye far from the first
        look = [{"id": 7, "eye": [2.25, 2.25, 1.0], "at": [[2.75, 2.25, -1.0], [4.0, 2.25, 1.0], [2.25, 2.25, 0.1]]},
                {"id": 8, "eye": [5.25, 2.25, 1.0], "at": [[5.25, 2.3, -1.0], [4.0, 2.25, -1.0]]},
                {"id": 9, "eye": [-9.0, 2.25, 1.0], "at": [[-8.0, 2.25, -1.0]]}]
        f, g, h = plans(1, look)
        assert f["sees"] == [False, True, True] and g["sees"] == [True, False] and h["sees"] == [True], (f, g, h)
        assert plans(0, look[:1])[0]["sees"] is None
    return "a way of %.1f into the box, %.1f round the place that held the unit" % (a["length"], d["length"])


@check
def plan_carried():
    """The surfaces of an object that moves, in plan.py: read once from its model's collision meshes, each placed where its
    node's matrix is at the moment of the question. A wall of the object is between two places while it stands there and not
    once the object has gone on, nor for a question that does not name it; its floor is laid out for a way where it stands,
    and again once it has moved; an object with no collision model has none."""
    tags, thing, definition, model, shape = 0x100000, 0x200000, 0x300000, 0x400000, 0x500000
    regions, looks, meshes, bare = 0x600000, 0x610000, 0x620000, 0x700000
    at = [10.0, 0.0, 0.0]

    class Memory:
        reads = 0

        def words(self):
            got = {thing: ("<I", 0xe0000005), thing + carriers.CARRIER_MATRICES: ("<h", 0x200), bare: ("<I", 0xe0000008),
                   bare + carriers.CARRIER_MATRICES: ("<h", 0x200),
                   tags + 16 * 5 + 8: ("<I", definition), definition + carriers.CARRIER_MODEL: ("<I", 0xe0000006),
                   tags + 16 * 6 + 8: ("<I", model), tags + 16 * 7 + 8: ("<I", shape), tags + 16 * 8 + 8: ("<I", 0x710000),
                   0x710000 + carriers.CARRIER_MODEL: ("<I", 0xffffffff),
                   shape + surfaces.SHAPE_REGIONS: ("<iI", 1, regions), regions + surfaces.SHAPE_LOOKS: ("<iI", 2, looks),
                   looks + surfaces.SHAPE_MESHES: ("<iI", 2, meshes), meshes: ("<h", 0), meshes + surfaces.SHAPE_MESH: ("<h", 1)}
            for node, turned in ((0, (1, 0, 0, 0, 1, 0)), (1, (0, 1, 0, -1, 0, 0))):
                got[thing + 0x200 + carriers.CARRIER_MATRIX * node] = ("<13f", 1.0) + turned + (0, 0, 1) + tuple(at)
            return got

        def bytes(self, address, size):
            if address == model:
                Memory.reads += 1
                return struct.pack("<64I", *([0] * 10 + [surfaces.SHAPE_GROUP, 0xffffffff, 0, surfaces.SHAPE_GROUP, 0xe0000007] + [0] * 49))
            raw = struct.pack(*self.words()[address]) if address in self.words() else None
            return raw if raw is not None and len(raw) == size else None

        def get(self, address, form):
            raw = self.bytes(address, struct.calcsize(form))
            return None if raw is None else struct.unpack(form, raw)

        def word(self, address):
            got = self.get(address, "<I")
            return got[0] if got else 0

    class Mesh:
        """Mesh 0 a floor 4 by 4, mesh 1 a wall across its node's x, 1 ahead."""
        @staticmethod
        def polygons(held_memory, mesh):
            if mesh == meshes + surfaces.SHAPE_POLYGONS:
                return [([[-2, -2, 0], [2, -2, 0], [2, 2, 0], [-2, 2, 0]], [0, 0, 1])]
            return [([[1, -2, 0], [1, 2, 0], [1, 2, 3], [1, -2, 3]], [1, 0, 0])]
    p = Planner(type("Source", (), {"Mesh": Mesh}), Memory())
    p.level, p.round_eye = lambda: None, lambda eye: []
    on, ask = [thing, tags], {"id": 1, "eye": [10.0, -1.0, 1.0], "at": [[10.0, 3.0, 1.0], [10.0, 0.5, 1.0], [10.0, -1.0, -2.0]]}
    # (node 1 is turned a quarter to the left: its wall lies across the world's y, at 1; the floor hides what is under it)
    first = p.answer(dict(ask, on=on))["sees"]
    assert first == [False, True, False] and p.answer(dict(ask))["sees"] == [True] * 3 and \
        p.answer(dict(ask, on=[bare, tags]))["sees"] == [True] * 3, first
    at[0] = 30.0
    assert p.answer(dict(ask, on=on))["sees"] == [True] * 3 and Memory.reads == 1, Memory.reads
    # what a way is laid out over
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
    # (several objects named at once, one of them with no collision model)
    p.ride([[bare, tags], on])
    assert len(p.riding) == 2 and p.answer(dict(ask, on=[[bare, tags], on]))["sees"] == p.answer(dict(ask, on=on))["sees"], p.riding
    p.ways = "laid out"
    p.ride(None)
    assert p.ways is None and not p.riding
    return "a wall of it between two places where it stands, gone with it; its 2 meshes read once"


@check
def way_file_check():
    """The way file's check against a level with no game running (plan.py --check): the legs a planner finds no way for, or
    only one much longer, by their numbers; the weapons lying within NEAR_WAY of a way, each at the leg that passes nearest,
    and whether near enough for its rounds; a file's own frame turned to the world's. No level is read here."""
    asked = []

    def answer(req):
        asked.append(req)
        a, b = req["from"], req["to"]
        shut = a[0] < 5.0 < b[0]
        long = b[1] > 3.0
        return {"whole": not shut, "length": (9.0 if long else 1.0) * math.dist(a, b)}
    places = [[0.0, 0.0, 0.0], [4.0, 0.0, 0.0], [8.0, 0.0, 0.0], [8.0, 2.0, 0.0], [8.0, 6.0, 0.0]]
    assert way_check.legs_held(answer, places) == [2, 4] and len(asked) == 4 and all(q["margins"] == [way_check.LEG_ROOM] for q in asked)
    ways = {"start": [10.0, 20.0, 1.0, 90.0], "ways": {7: places, 9: [[0.0, 9.0, 0.0], [4.0, 9.0, 0.0]]}}
    world = way_check.world_ways(ways)
    assert max(abs(p - q) for p, q in zip(world[7][2], [10.0, 28.0, 1.0])) < 1e-6, world[7]
    lying = [(2, 72, (4.0, 0.5, -0.3)), (4, 20, (8.6, 3.0, -0.3)), (6, 8, (2.0, 7.0, -0.3)), (7, 32, (30.0, 30.0, 0.0))]
    got = way_check.passed_by(ways["ways"], lying)
    assert [(v, k, round(d, 2), one[0]) for v, k, d, one in got] == [(7, 1, 0.58, 2), (7, 4, 0.67, 4), (9, 1, 2.02, 6)], got
    assert got[0][2] < way_check.TAKEN_WITHIN < got[1][2]
    # a floor 4 by 2 in two halves, 0.35 under the places: in its middle, 0.1 from its edge, 0.1 past it, on a floor far below
    floors = [surfaces.flat_of([[x, 0.0, 0.0], [x + 2.0, 0.0, 0.0], [x + 2.0, 2.0, 0.0], [x, 2.0, 0.0]]) for x in (0.0, 2.0)]
    stand = [[2.0, 1.0, 0.35], [3.9, 1.0, 0.35], [4.1, 1.0, 0.35], [1.0, 1.0, 3.0]]
    assert way_check.off_floor(floors, stand) == [(2, True), (3, False), (4, False)], way_check.off_floor(floors, stand)
    return "4 legs, 2 told; 3 weapons of 4 by a way, one near enough; 3 places of 4 at or past a floor's edge"
