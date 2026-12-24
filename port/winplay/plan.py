#!/usr/bin/env python3
"""port/winplay/plan.py: plans ways through a going run's level, for run.py's
--plan-ways.

A process of its own beside the harness, so that a plan never holds the run's
loop up: it reads the loaded structure's collision mesh from the run's memory
with port/online's Mesh and Ways classes (menu_fight.py, port/online's; called by
path, never changed; they take only a process's memory and the image's
symbols), and answers one line of JSON for each line it is given. The memory
is a file the harness has opened for reading and hands down: the host may let
only a process's parent open it, and the harness is the run's. Nothing is
written to it, and nothing read from it is kept in a file.

usage: plan.py SOURCE            (SOURCE: the file with those classes)
       plan.py --check WAYFILE --data FOLDER     (no game: check_file below)

The first line in: {"file" (the memory's open file number), "moved" (the
image's base less the one it was linked for), "symbols" {name: address}}. Then
requests:

    {"id", "from" [x, y, z], "to" [x, y, z]}         a place, or
    {"id", "from" [x, y, z], "box" {the volume's position, forward, up,
     extents as run.py reads them}}                  inside a trigger volume
    and with either: "blocked" [[x, y, z], ...], places the player was held
    at, "avoid" [[x, y, radius], ...], places to keep off, "via" [[x, y, z],
    ...], a way known to lead there: when none is found all the way, one to
    the furthest of its places that can be come to is ("via" in the answer:
    its number from 0), "near" true, for a place that may have no floor (an
    enemy in the air or on a loose thing): the way to the place nearest to it;
    "margins" [m, ...], in place of MARGINS

A third question asks what can be seen from a place:

    {"id", "eye" [x, y, z], "at" [[x, y, z], ...]}

answered by {"id", "sees" [true or false, ...]}: whether the straight line to
each passes no surface of the mesh. A door or a machine is no part of it.

Either question may have "on" [an object's address, the address of the level's
table of definitions], or a list of such pairs: that object's own collision surfaces count
too, each where the object's nodes have it at that moment, for a sight line
and for a way over it (a level's end is fought on an object that moves; the
rounds of a unit's went into its walls, and none of its floors was in
any plan).

Only the part of the level round the two points is laid out on the classes'
grid (MARGINS, a wider part when the first has no way), each surface cut to
it: a campaign level laid out whole took 10 GB in one of the class's four
processes, for a single far surface can cover millions of columns.

Every point is the centre of the player's unit, in the world. The answer:
{"id", "way" [[x, y, z, how], ...] or null, "whole": whether the way gets
there (else it ends at the place nearest to it that can be reached), "left":
how far from there it ends, "length", "seconds", "why"}. HOW is walk, drop
or jump: how the leg to that place is made.
"""
import heapq
import importlib.util
import json
import math
import os
import resource
import struct
import sys
import time

import run

UNIT_UP = 0.35          # the unit's centre over its floor, when the floor under it is not found
UNIT_LEAST, UNIT_MOST = 0.1, 0.9        # a height over the floor outside these is a unit in the air
LEG = 2.0               # the longest leg of a way: a place is kept at least this often
INSIDE = 0.3            # a place this far inside the box's sides is taken before one at its edge
PLACES_MOST = 400000    # places looked at in one search
AVOID_COST = 25.0       # what a step inside an avoided place costs more
BLOCKED_COST = 6.0      # and one at a place that held the player
MARGINS = (10.0, 28.0)  # how far beyond the unit and the goal the laid out part reaches, flat
MARGIN_UP = 6.0         # and up and down
VIA_HIGH = 0.5          # a kept way's place and the floor under it differ by no more in height
MEMORY_MOST = 6 << 30   # bytes this process may take
SIGHT_FAR = 16.0        # the surfaces this far from the eye are kept for the questions after it,
SIGHT_MOVED = 4.0       # until it is this far from there
SIGHT_ENDS = (0.05, 0.25)       # left out of a line at its eye and at its other end
# an object's collision model, as the game goes to it (the object's definition,
# its model, that one's collision model: the handle in the reference of the
# group below among the model's first bytes): its regions, their first looks,
# those looks' meshes, each with the number of the node it moves with; a node's
# matrix as run.py's CARRIER_* reads it
SHAPE_GROUP, SHAPE_IN = 0x636f6c6c, 0x100
SHAPE_REGIONS, SHAPE_REGION, SHAPE_LOOKS, SHAPE_MESHES, SHAPE_MESH, SHAPE_POLYGONS = 0x1c, 0xc, 4, 4, 0x44, 4
SHAPE_MOST = 256
CARRIED_LAID = 0.1      # the part laid out for ways is laid out anew once the object is this far from where it was


def load_source(path):
    spec = importlib.util.spec_from_file_location("winplay_plan_source", path)
    module = importlib.util.module_from_spec(spec)
    sys.modules[spec.name] = module
    spec.loader.exec_module(module)
    return module


class Memory:
    """The run's memory as the Mesh class reads it, over the open file
    NUMBER."""

    def __init__(self, number, moved, symbols):
        self.file = os.fdopen(number, "rb", buffering=0)
        self.symbols = dict((n, a + moved) for n, a in symbols.items())

    def bytes(self, address, size):
        try:
            self.file.seek(address)
            data = self.file.read(size)
        except (OSError, ValueError, OverflowError):
            return None
        return data if len(data) == size else None

    def get(self, address, form):
        data = self.bytes(address, struct.calcsize(form))
        return None if data is None else struct.unpack(form, data)

    def word(self, address):
        got = self.get(address, "<I")
        return got[0] if got else 0

    def pointer(self, name):
        return self.word(self.symbols[name])


class Planner:
    """Ways over the structure loaded now; its surfaces read anew when
    another one is loaded."""

    def __init__(self, source, memory):
        self.source, self.memory = source, memory
        self.key, self.lots, self.ways, self.held = None, None, None, []
        self.corners, self.laid = None, 0
        self.near, self.near_at = [], None      # the surfaces round the last eye
        self.shapes, self.riding, self.riding_at = {}, [], None     # an object's meshes by its model; as laid out last

    def level(self):
        """Reads the loaded structure's surfaces, once for each structure:
        its own mesh and its instances' (Mesh's records, by the source's
        own constants). Returns why there are none, or None."""
        src, memory = self.source, self.memory
        key = src.Mesh.where(memory)
        if key is None:
            return "no collision mesh is loaded"
        if self.lots is not None and key == self.key:
            return None
        self.lots, self.ways = None, None
        lots = [(src.Mesh.polygons(memory, memory.pointer("g_structure_collision_bsp")), None)]
        structure, read = memory.pointer("g_loaded_level_section"), {}
        count, data = memory.get(structure + src.INSTANCES, "<iI") or (0, 0)
        sections = memory.word(structure + src.SECTIONS)
        for i in range(max(0, min(count, 4096))):
            raw = memory.bytes(data + i * src.INSTANCE_SIZE, src.INSTANCE_SIZE)
            if raw is None:
                break
            section, = struct.unpack_from("<h", raw, src.INSTANCE_SECTION)
            if section < 0:
                continue
            if section not in read:
                read[section] = src.Mesh.polygons(memory, sections + section * src.SECTION_SIZE + src.SECTION_MESH)
            lots.append((read[section], struct.unpack_from("<13f", raw)))
        if src.Mesh.where(memory) != key:
            return "the level changed while its mesh was read"
        self.key, self.lots, self.held = key, [(p, m, self.bounds(p, m)) for p, m in lots if p], []
        self.near_at, self.shapes, self.riding, self.riding_at = None, {}, [], None
        return None

    def shape(self, data):
        """The collision meshes of the object whose definition's data is at
        DATA: [(node, polygons, their surfaces in the node's frame)]."""
        memory, tags = self.memory, self.tags

        def list_at(address):
            count, first = memory.get(address, "<iI") or (0, 0)
            return max(0, min(count, SHAPE_MOST)) if first else 0, first

        def tag(handle):
            return memory.word(tags + 16 * (handle & 0xffff) + 8) if handle not in (0, 0xffffffff) else 0
        model = tag(memory.word(data + run.CARRIER_MODEL))
        head, got = memory.bytes(model, SHAPE_IN) if model else None, []
        words = struct.unpack("<%dI" % (SHAPE_IN // 4), head) if head else ()
        at = next((tag(b) for a, b in zip(words, words[1:]) if a == SHAPE_GROUP and b != 0xffffffff), 0)
        if not at:
            return got
        regions, first = list_at(at + SHAPE_REGIONS)
        for r in range(regions):
            looks, look = list_at(first + r * SHAPE_REGION + SHAPE_LOOKS)
            meshes, mesh = list_at(look + SHAPE_MESHES) if looks else (0, 0)
            for k in range(meshes):
                node = memory.get(mesh + k * SHAPE_MESH, "<h")
                polygons = self.source.Mesh.polygons(memory, mesh + k * SHAPE_MESH + SHAPE_POLYGONS)
                if node and node[0] >= 0 and polygons:
                    got.append((node[0], polygons, [q for q in (self.flat_of(c) for c, _ in polygons) if q]))
        return got

    def carried(self, on):
        """The meshes of the object ON (its address, the definitions') as it
        stands now: [(polygons, its node's matrix, surfaces in the node's
        frame)]."""
        memory, (obj, self.tags) = self.memory, on
        handle = memory.word(obj)
        data = memory.word(self.tags + 16 * (handle & 0xffff) + 8) if handle else 0
        if not data:
            return []
        if data not in self.shapes:
            self.shapes[data] = self.shape(data)
        offset, got = memory.get(obj + run.CARRIER_MATRICES, "<h"), []
        for node, polygons, surfaces in self.shapes[data] if offset else ():
            m = memory.get(obj + offset[0] + run.CARRIER_MATRIX * node, "<13f")
            if m and m[0] > 0.0:
                got.append((polygons, m, surfaces))
        return got

    def all_carried(self, on):
        """The same of all the objects of ON: one such pair, or a list of them; none for None."""
        return [m for one in (on if on and isinstance(on[0], list) else [on] if on else []) for m in self.carried(one)]

    def ride(self, on):
        """Has the object ON among what a way is laid out over, as it stands
        now; none where ON is None."""
        now_ = self.all_carried(on)
        at = [m for _, m, _ in now_]
        if self.riding_at is not None and len(at) == len(self.riding_at) and all(
                math.dist(a[10:13], b[10:13]) <= CARRIED_LAID and math.dist(a[1:4], b[1:4]) <= CARRIED_LAID
                for a, b in zip(at, self.riding_at)):
            return
        if at or self.riding:
            self.ways = None
        self.riding, self.riding_at = [(p, m, self.bounds(p, m)) for p, m, _ in now_], at

    @staticmethod
    def moved(points, matrix):
        if matrix is None:
            return points
        scale, f, l, u, p = matrix[0], matrix[1:4], matrix[4:7], matrix[7:10], matrix[10:13]
        return [[p[k] + scale * (f[k] * c[0] + l[k] * c[1] + u[k] * c[2]) for k in range(3)] for c in points]

    def bounds(self, polygons, matrix):
        """The box, in the world, round what POLYGONS are placed at."""
        low = [min(c[k] for corners, _ in polygons for c in corners) for k in range(3)]
        high = [max(c[k] for corners, _ in polygons for c in corners) for k in range(3)]
        ends = self.moved([[(low, high)[(i >> k) & 1][k] for k in range(3)] for i in range(8)], matrix)
        return [min(c[k] for c in ends) for k in range(3)], [max(c[k] for c in ends) for k in range(3)]

    @staticmethod
    def cut(points, low, high):
        """The part of the convex POINTS between LOW and HIGH, flat."""
        for k in (0, 1):
            for at, sign in ((low[k], 1.0), (high[k], -1.0)):
                got, a = [], points[-1] if points else None
                for b in points:
                    da, db = sign * (a[k] - at), sign * (b[k] - at)
                    if (da < 0.0) != (db < 0.0):
                        t = da / (da - db)
                        got.append([a[j] + t * (b[j] - a[j]) for j in range(3)])
                    if db >= 0.0:
                        got.append(b)
                    a = b
                points = got
        return points

    def part(self, low, high):
        """The Ways over the part of the structure between two corners."""
        mesh, laid = self.source.Mesh(), 0
        mesh.low = math.floor(low[2]) - 1.0
        for polygons, matrix, (a, b) in self.lots + self.riding:
            if any(a[k] > high[k] or b[k] < low[k] for k in range(3)):
                continue
            for corners, normal in polygons:
                corners = self.moved(corners, matrix)
                if any(min(c[k] for c in corners) > high[k] or max(c[k] for c in corners) < low[k] for k in range(3)):
                    continue
                corners = self.cut(corners, low, high)
                if len(corners) < 3:
                    continue
                if matrix is not None:
                    normal = [matrix[1 + k] * normal[0] + matrix[4 + k] * normal[1] + matrix[7 + k] * normal[2]
                              for k in range(3)]
                laid += 1
                mesh.lay([(corners, normal)], None)
        mesh.stand()
        self.ways, self.corners, self.laid = self.source.Ways(mesh), (low, high), laid
        for b in self.held:
            self.ways.blocked(b, BLOCKED_COST)

    def around(self, points, margin):
        """Lays out the part round POINTS unless the one laid out holds
        it."""
        low = [min(p[k] for p in points) - (margin if k < 2 else MARGIN_UP) for k in range(3)]
        high = [max(p[k] for p in points) + (margin if k < 2 else MARGIN_UP) for k in range(3)]
        if self.ways is None or any(self.corners[0][k] > low[k] + 0.5 * (k < 2) * margin or
                                    self.corners[1][k] < high[k] - 0.5 * (k < 2) * margin for k in range(3)):
            self.part(low, high)

    def goals(self, req, up):
        """(the places the way may end at, the middle of what is wanted)."""
        w, box = self.ways, req.get("box")
        if not box:
            place = w.place([req["to"][0], req["to"][1], req["to"][2] - up + 0.2])
            return ([place] if place else []), req["to"]
        where = [box[k] for k in ("position", "forward", "up")]
        centre, cell = run.volume_centre(*where, box["extents"]), self.source.CELL
        n = int(0.5 * math.hypot(box["extents"][0], box["extents"][1]) / cell) + 2
        cx, cy = int(math.floor(centre[0] / cell)), int(math.floor(centre[1] / cell))
        deep, some = [], []
        for x in range(cx - n, cx + n + 1):
            for y in range(cy - n, cy + n + 1):
                for i, z in enumerate(w.mesh.floors.get((x, y), ())):
                    p = [(x + 0.5) * cell, (y + 0.5) * cell, z + up]
                    inside, local = run.volume_inside(p, *where, box["extents"])
                    if inside:
                        some.append((x, y, i))
                        if all(INSIDE <= local[k] <= box["extents"][k] - INSIDE for k in (0, 1)):
                            deep.append((x, y, i))
        return deep or some, centre

    def search(self, start, goals, centre, avoid):
        """The cheapest way from START to any of GOALS: ([(place, how)],
        whether it is one of them); without one, to the place that comes
        nearest to CENTRE."""
        w, goals = self.ways, set(goals)
        point = w.point
        reach = max([math.hypot(point(g)[0] - centre[0], point(g)[1] - centre[1]) for g in goals] or [0.0])

        def away(q):
            return math.hypot(q[0] - centre[0], q[1] - centre[1])

        came, cost, done = {start: (None, None)}, {start: 0.0}, set()
        heap, best, end = [(0.0, start)], None, None
        while heap and len(done) < PLACES_MOST:
            _, place = heapq.heappop(heap)
            if place in done:
                continue
            done.add(place)
            if place in goals:
                end = place
                break
            q = point(place)
            near = away(q) + 2.0 * abs(q[2] - centre[2])
            if best is None or near < best[0]:
                best = (near, place)
            for other, length, how in w.steps(place):
                if other in done:
                    continue
                q = point(other)
                c = cost[place] + length * (1.0 + 0.12 * w.edge(other)) + w.worse.get(other, 0.0) + \
                    (AVOID_COST if any(math.hypot(q[0] - x, q[1] - y) <= r for x, y, r in avoid) else 0.0)
                if c < cost.get(other, 1e9):
                    cost[other], came[other] = c, (place, how)
                    heapq.heappush(heap, (c + max(0.0, away(q) - reach), other))
        place, out = end if end is not None else best[1], []
        while place is not None:
            before, how = came[place]
            out.append((place, how))
            place = before
        return out[::-1], end is not None

    def places(self, way):
        """The way's places, those of a straight leg of LEG at most left
        out: [(place, how)] after the first."""
        w, out, i, cell = self.ways, [], 0, self.source.CELL
        held = set(p[:2] for p in w.worse)

        def free(p, q):
            # no straight leg over a place that held the unit
            a, b = w.point(p), w.point(q)
            n = int(run.flat(a, b) / (0.5 * cell)) + 1
            return not any((int(math.floor((a[0] + (b[0] - a[0]) * k / n) / cell)),
                            int(math.floor((a[1] + (b[1] - a[1]) * k / n) / cell))) in held for k in range(1, n))
        while i < len(way) - 1:
            j = i + 1
            while j + 1 < len(way) and way[j][1] == way[j + 1][1] == "walk" and \
                    run.flat(w.point(way[i][0]), w.point(way[j + 1][0])) <= LEG and \
                    w.straight(way[i][0], way[j + 1][0]) and (not held or free(way[i][0], way[j + 1][0])):
                j += 1
            out.append(way[j])
            i = j
        return out

    def surfaces(self, eye):
        """The surfaces near EYE: [(low corner, high corner, the plane's
        normal and distance, points)], kept while the eye stays near."""
        if self.near_at is not None and math.dist(eye, self.near_at) <= SIGHT_MOVED:
            return self.near
        low, high = [c - SIGHT_FAR for c in eye], [c + SIGHT_FAR for c in eye]
        self.near, self.near_at = [], list(eye)
        for polygons, matrix, (a, b) in self.lots:
            if any(a[k] > high[k] or b[k] < low[k] for k in range(3)):
                continue
            for corners, _ in polygons:
                p = self.moved(corners, matrix)
                if any(min(c[k] for c in p) > high[k] or max(c[k] for c in p) < low[k] for k in range(3)):
                    continue
                q = self.flat_of(p)
                if q:
                    self.near.append(q)
        return self.near

    def within(self, places):
        """The level's surfaces about PLACES, as crosses() takes them."""
        low, high = [min(p[k] for p in places) - 2.0 for k in range(3)], [max(p[k] for p in places) + 2.0 for k in range(3)]
        got = []
        for polygons, matrix, (a, b) in self.lots:
            if any(a[k] > high[k] or b[k] < low[k] for k in range(3)):
                continue
            for corners, _ in polygons:
                q = self.flat_of(self.moved(corners, matrix))
                if q and all(q[0][k] <= high[k] and q[1][k] >= low[k] for k in range(3)):
                    got.append(q)
        return got

    @staticmethod
    def flat_of(p):
        """The surface with the corners P as crosses() takes it: (low corner,
        high corner, the plane's normal and distance, points); None for one
        with no area."""
        # (the normal over all its corners: a mesh's plane is not placed with its points)
        n = [sum((c[(k + 1) % 3] - d[(k + 1) % 3]) * (c[(k + 2) % 3] + d[(k + 2) % 3])
                 for c, d in zip(p, p[1:] + p[:1])) for k in range(3)]
        size = math.sqrt(sum(x * x for x in n))
        if size <= 1e-9:
            return None
        n = [x / size for x in n]
        return [min(c[k] for c in p) for k in range(3)], [max(c[k] for c in p) for k in range(3)], n, \
            sum(n[k] * p[0][k] for k in range(3)), p

    @staticmethod
    def crosses(a, b, surface):
        """Whether the line from A to B passes through the convex SURFACE."""
        least, most, n, d, p = surface
        for k in range(3):
            if min(a[k], b[k]) > most[k] or max(a[k], b[k]) < least[k]:
                return False
        da, db = sum(n[k] * a[k] for k in range(3)) - d, sum(n[k] * b[k] for k in range(3)) - d
        if da * db >= 0.0:
            return False
        q = [a[k] + da / (da - db) * (b[k] - a[k]) for k in range(3)]
        k = max(range(3), key=lambda i: abs(n[i]))      # flat along its steepest axis
        i, j, side = (k + 1) % 3, (k + 2) % 3, 0
        for c, e in zip(p, p[1:] + p[:1]):
            turn = (e[i] - c[i]) * (q[j] - c[j]) - (e[j] - c[j]) * (q[i] - c[i])
            if abs(turn) > 1e-9:
                if side and (turn > 0.0) != (side > 0):
                    return False
                side = 1 if turn > 0.0 else -1
        return True

    def sees(self, req):
        """Which of the places AT can be seen from the EYE."""
        why = self.level()
        if why is not None:
            return {"id": req.get("id"), "sees": None, "why": why}
        eye, got = req["eye"], []
        near, moving = self.surfaces(eye), self.all_carried(req.get("on"))
        for at in req["at"]:
            far = math.dist(eye, at)
            if far <= sum(SIGHT_ENDS):
                got.append(True)
                continue
            a = [eye[k] + SIGHT_ENDS[0] / far * (at[k] - eye[k]) for k in range(3)]
            b = [at[k] + SIGHT_ENDS[1] / far * (eye[k] - at[k]) for k in range(3)]
            clear = not any(self.crosses(a, b, surface) for surface in near)
            for _, m, surfaces in moving if clear else ():
                c, d = run.to_node(m, a), run.to_node(m, b)
                if any(self.crosses(c, d, surface) for surface in surfaces):
                    clear = False
                    break
            got.append(clear)
        return {"id": req.get("id"), "sees": got, "why": None}

    def answer(self, req):
        if "eye" in req:
            return self.sees(req)
        began = time.time()
        got = {"id": req.get("id"), "way": None, "whole": False, "left": None, "length": None, "why": None}
        got["why"] = self.level()
        if got["why"] is None:
            self.ride(req.get("on"))
        a, box = req["from"], req.get("box")
        aim = req["to"] if not box else run.volume_centre(*[box[k] for k in ("position", "forward", "up", "extents")])
        for margin in (req.get("margins") or MARGINS) if got["why"] is None else ():
            self.around([a, aim], margin)
            self.plan(req, got, a, aim)
            if got["whole"]:
                break
        if got["way"] is not None and not got["whole"] and req.get("via"):
            self.by_way(req, got, a)
        got["seconds"], got["surfaces"] = round(time.time() - began, 2), self.laid
        return got

    def by_way(self, req, got, a):
        """No way all the way there, but a kept way ("via", its places)
        goes there: the way to the furthest of its places that can be come
        to, GOT["via"] its number."""
        w, up = self.ways, self.up
        start = w.place(a)
        for k in range(len(req["via"]) - 1, -1, -1):
            goals, centre = self.goals({"to": req["via"][k]}, up)
            if not goals or abs(w.point(goals[0])[2] + up - req["via"][k][2]) > VIA_HIGH:
                continue
            way, whole = self.search(start, goals, centre, req.get("avoid") or [])
            if whole:
                got.update(via=k, whole=True, why=None, left=0.0)
                self.told(got, way, up)
                return

    def told(self, got, way, up):
        """GOT with a search's WAY in it."""
        w = self.ways
        points = [w.point(p) for p, _ in way]
        got["length"] = round(sum(run.flat(p, q) for p, q in zip(points, points[1:])), 2)
        got["way"] = [[round(q[0], 3), round(q[1], 3), round(q[2] + up, 3), how]
                      for q, how in ((w.point(p), how) for p, how in self.places(way))]

    def plan(self, req, got, a, aim):
        """One search over the part laid out: GOT filled in."""
        w = self.ways
        start = w.place(a)
        up = a[2] - w.height(start) if start else UNIT_UP
        self.up = up = up if UNIT_LEAST <= up <= UNIT_MOST else UNIT_UP
        for b in req.get("blocked") or []:
            b = [b[0], b[1], b[2] - up + 0.1]
            if b not in self.held:
                self.held.append(b)
                w.blocked(b, BLOCKED_COST)
        goals, centre = self.goals(req, up)
        if start is None:
            got["why"] = "no floor under the unit"
            return
        if not goals and not req.get("box") and not req.get("near"):
            got["why"] = "no floor at the place"
            return
        way, got["whole"] = self.search(start, goals, centre, req.get("avoid") or [])
        self.told(got, way, up)
        got["left"] = round(run.flat(w.point(way[-1][0]), centre), 2)
        got["why"] = None if got["whole"] else "no way all the way there" if goals else "no floor at the place"


# A way file against the user's own copy of its level, with no game
# running. The level's file is read in place, by port/play's reader (ways.py,
# port/play's), and numbers alone are printed: the legs a unit cannot walk on the
# level's own floors, and the weapons the level lays out within NEAR_WAY of a way,
# with how near it passes. The game gives a unit the rounds of a lying weapon of
# a kind it holds within the unit's radius and 0.3 (src/player_interaction.cpp).
NEAR_WAY, TAKEN_WITHIN, LEG_LONGER, LEG_ROOM = 3.0, 0.66, 1.35, 3.0
# And the places with no floor under them, or none FOOT_ROOM to one of their
# sides: a leg that cuts a corner is short enough to pass for one that can be walked, and a unit
# fell at such a corner of the fifth level's gallery, its place 0.1 past the edge.
FOOT_ROOM, FOOT_UNDER, FOOT_OVER = 0.25, 1.2, 0.2
WEAPONS_AT, WEAPON_BYTES, WEAPON_ROUNDS_AT = 0x90, 0x54, 0x4c


def world_ways(ways):
    """{volume: its way's places as points of the world}."""
    x, y, z, yaw = ways["start"] or [0.0] * 4
    frame = ([x, y, z], math.radians(yaw))
    return {v: [run.frame_to_world(frame, q) for q in places] for v, places in ways["ways"].items()}


def legs_held(answer, places):
    """The numbers of the legs of a way that ANSWER (a planner's) finds no
    way for, or one LEG_LONGER as long."""
    got = []
    for k, (a, b) in enumerate(zip(places, places[1:]), 1):
        r = answer({"id": k, "from": a, "to": b, "margins": [LEG_ROOM]})
        if not r["whole"] or r["length"] > LEG_LONGER * math.dist(a, b) + 0.5:
            got.append(k)
    return got


def off_floor(surfaces, places):
    """The numbers of PLACES (each a unit's centre) with no floor among
    SURFACES (flat_of's) under them or under one of the four places FOOT_ROOM
    beside them: [(number, whether there is one right under it)]."""
    got = []
    for k, (x, y, z) in enumerate(places, 1):
        # (a hair off round numbers: a line through an edge two surfaces share crosses neither)
        x, y = x + 0.0013, y + 0.0017
        near = [s for s in surfaces if s[0][0] - FOOT_ROOM <= x <= s[1][0] + FOOT_ROOM and s[0][1] - FOOT_ROOM <= y <=
                s[1][1] + FOOT_ROOM and s[0][2] <= z + FOOT_OVER and s[1][2] >= z - FOOT_UNDER]
        floor = [any(Planner.crosses([x + a, y + b, z + FOOT_OVER], [x + a, y + b, z - FOOT_UNDER], s) for s in near)
                 for a, b in ((0.0, 0.0), (FOOT_ROOM, 0.0), (-FOOT_ROOM, 0.0), (0.0, FOOT_ROOM), (0.0, -FOOT_ROOM))]
        if not all(floor):
            got.append((k, floor[0]))
    return got


def passed_by(ways, lying):
    """[(volume, number of the leg, how near it passes, the weapon)] for each
    of LYING ((kind, rounds, place), ...) within NEAR_WAY of a way: its
    nearest leg."""
    got = []
    for one in lying:
        near = []
        for v, places in ways.items():
            for k, (a, b) in enumerate(zip(places, places[1:]), 1):
                ab, ap = [b[j] - a[j] for j in range(3)], [one[2][j] - a[j] for j in range(3)]
                part = min(1.0, max(0.0, sum(p * q for p, q in zip(ab, ap)) / (sum(p * p for p in ab) or 1.0)))
                near.append((math.dist([a[j] + part * ab[j] for j in range(3)], one[2]), v, k))
        if near and min(near)[0] <= NEAR_WAY:
            away, v, k = min(near)
            got.append((v, k, away, one))
    return sorted(got)


def check_file(path, folder):
    """The lines of the check (above) of the way file at PATH against the
    level in FOLDER with as many trigger volumes as it names."""
    port = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    maps = load_source(os.path.join(port, "play", "ways.py"))
    ways = run.read_ways(path)
    level, _ = maps.level(folder, ways["level"])
    points, held = world_ways(ways), {}
    for index in range(level.list(level.scenario + maps.STRUCTURES)[0]):
        level.structure(index)
        planner = Planner(maps.menu_fight, level)
        if planner.level() is not None:
            continue
        for v, places in points.items():
            # (a level of several structures: a way belongs to the one that holds most of its legs)
            bad = legs_held(planner.answer, places)
            if v not in held or len(bad) < len(held[v][1]):
                held[v] = (index, bad, off_floor(planner.within(places), places))
    lines = []
    for v, (index, bad, off) in sorted(held.items()):
        lines.append("way to volume %d: %d legs, on structure %d; %s" % (
            v, len(points[v]) - 1, index, "each can be walked" if not bad else "no way over the level's own floors for leg%s %s" % (
                "" if len(bad) == 1 else "s", ", ".join(map(str, bad)))))
        for under, what in ((False, "no floor under place%s %s"), (True, "a floor's edge within %g of place%%s %%s" % FOOT_ROOM)):
            some = [str(k) for k, right in off if right == under]
            if some:
                lines.append("  " + what % ("" if len(some) == 1 else "s", ", ".join(some)))
    count, first = level.list(level.scenario + WEAPONS_AT)
    lying = []
    for k in range(count):
        at = first + k * WEAPON_BYTES
        # (the first of its two numbers is all the rounds it has in the running game: 60, 36 and 12 read of three kinds)
        lying.append((level.get(at, "<h")[0], level.get(at + WEAPON_ROUNDS_AT, "<h")[0], level.get(at + 8, "<3f")))
    for v, k, away, (kind, rounds, place) in passed_by(points, lying):
        lines.append("a weapon of kind %d with %d rounds lies at %s: leg %d of the way to %d passes %.2f from it%s" % (
            kind, rounds, " ".join("%.1f" % x for x in place), k, v, away,
            ", near enough for its rounds" if away <= TAKEN_WITHIN else ""))
    return lines


def main():
    if len(sys.argv) == 5 and sys.argv[1] == "--check" and sys.argv[3] == "--data":
        print("\n".join(check_file(sys.argv[2], sys.argv[4])))
        return
    if len(sys.argv) != 2 or not os.path.isfile(sys.argv[1]):
        sys.exit("plan.py: one argument, the file with the Mesh and Ways classes")
    resource.setrlimit(resource.RLIMIT_AS, (MEMORY_MOST, MEMORY_MOST))
    source = load_source(sys.argv[1])
    first = json.loads(sys.stdin.readline())
    planner = Planner(source, Memory(first["file"], first["moved"], first["symbols"]))
    for line in sys.stdin:
        if not line.strip():
            continue
        req = json.loads(line)
        try:
            got = planner.answer(req)
        except Exception as e:
            # a level half loaded, or gone: this plan alone fails
            got = {"id": req.get("id"), "way": None, "whole": False, "why": "%s: %s" % (type(e).__name__, e)}
            planner.lots, planner.ways = None, None
        sys.stdout.write(json.dumps(got) + "\n")
        sys.stdout.flush()


if __name__ == "__main__":
    main()
