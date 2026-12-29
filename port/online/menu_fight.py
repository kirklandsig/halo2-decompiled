"""port/online/menu_fight.py: the menu runner's "fight" step steers a player
toward opponents and attacks them until the round ends by score or time.

Read the game state from the copy's memory. Send all controls through
menu_pad.c's "steer" lines in the pad file. Nothing writes to game memory.

- Mesh builds a grid from the loaded map's collision surfaces and placed
  instances. It records floors and solid layers and checks lines of sight.
- Ways finds routes over that grid by walking, dropping and jumping.
- Fighter prefers the nearest visible enemy, falling back to the nearest
  living enemy. It steers, aims and attacks through the gamepad. A player
  low on ammunition can instead head for the last known position of its
  last enemy.

All routes come from the loaded map. No map-specific locations are stored.

Start at Fighter.step, which looks at the game once and writes at most one
steer line. port/play, port/winplay and port/longrun use Mesh and Ways for
routes of their own, and port/play sets STEP, JUMP and DROP to other values.
"""
import heapq
import math
import os
import pickle
import struct
import subprocess
import sys
import threading
import time

# the game's globals this file reads, by their names in the image's symbols
SYMBOLS = ("g_loaded_level_section", "g_structure_collision_bsp", "g_player_records",
           "g_local_player_assignments", "g_object_headers", "g_player_control_globals",
           "g_multiplayer_match_state", "g_current_game",
           "g_game_time_globals", "g_render_view_storage", "menu_pad_reads")

# the structure (g_loaded_level_section): its instances' definitions and the instances
# (include/main/globals.h's s_structure_bsp_tag and include/maps/structure_geometry.h's s_structure_geometry_instance)
SECTIONS, SECTION_SIZE, SECTION_MESH = 0x13c, 0xc8, 0x70
INSTANCES, INSTANCE_SIZE, INSTANCE_SECTION = 0x140, 0x58, 0x34
MAX_INSTANCES = 4096
# a collision mesh (g_structure_collision_bsp, and a section's + 0x70): planes, surfaces of 8
# bytes, edges of 12, vertices of 16 (src/effects/decal_placement.cpp's
# s_decal_mesh_view and its records)
MESH_PLANES, MESH_FACES, MESH_EDGES, MESH_VERTICES = 0x08, 0x28, 0x30, 0x38
MESH_RECORD_LIMIT = 200000  # reject a whole block at or above this count
MAX_FACE_EDGES = 64
PLANE_INDEX_MASK = 0x7fff
PLANE_REVERSE_NORMAL = 0x8000
# the data arrays (include/base/data_array.h), a player (include/players/player_datum.h)
# and an object (include/objects/object_datum.h)
POOL_HIGH_WATER, POOL_DATA = 0x38, 0x44
PLAYER_SIZE, PLAYER_UNIT = 0x21c, 0x2c
HEADER_SIZE, HEADER_OBJECT = 12, 8
OBJECT_CENTER, OBJECT_POSITION, OBJECT_BODY = 0x30, 0x64, 0xec
# a unit's weapons (src/characters/units.cpp), and a weapon's first magazine: its
# rounds not loaded and loaded (src/weapons/weapons.cpp)
UNIT_WEAPONS, WEAPON_ROUNDS = 0x218, 0x22a
FIRST_LOCAL_PLAYER = 0xc    # s_local_player_assignments.players_by_user[0]
GAME_TIME_FIELD = 8               # s_game_time_globals.game_time
# the first local player's control entry: its view's angles
# (include/main/globals.h's s_player_control_globals_view)
CONTROL_ENTRY, CONTROL_FACING = 0x14, 0x10
# the engine's globals: each player's score (include/game_rules/game_engine_shared_rules.h), and
# the game's options: its score and time limits (include/main/globals.h,
# src/game_rules/game_engine_authority_transfer.cpp)
SCORES, SCORE_SIZE, SCORE_PLAYERS = 0x304 + 4, 0x1c, 16
OPTIONS_SCORE = 0x18c   # Score limit followed by the time limit in seconds.
# Steer only while ROUND_STATE is ROUND_PLAYED and REQUESTED_ROUND_STATE is not FINISHED.
# The first state governs scoring (game_engine_add_player_score). The second
# is the requested round state (game_engine_win_round).
ROUND_STATE, ROUND_PLAYED = 0x6c, 1
REQUESTED_ROUND_STATE, FINISHED = 0xc04, 2

CELL = 0.2              # the grid's columns are this wide
LAYER = 0.1             # and their solid parts are marked in layers this high
LAYER_ORIGIN = -200.0   # world height at the bottom of layer zero, unless a mesh has its own (Mesh.low)
COLUMN_BOUNDARY_INSET = 0.004  # ignore slivers at the edges of a steep surface
FLOOR_EDGE_MARGIN = 1e-4       # include column centers this close to a floor's edge along Y
STEP_MARGIN = 0.02             # start the body check this far above a step
STEP = 0.28             # a floor this much higher is walked onto
JUMP = 0.6              # and this much higher is jumped onto
DROP = 4.0              # a floor this much lower is dropped onto
DROP_CLEARANCE_START = 0.15  # above the departure floor between the two columns
JUMP_CLEARANCE_START = 0.17  # above the landing floor along the whole jump
HEAD = 0.68             # a player's height
# These two limits decide how Mesh.lay marks a surface. level() gives a height at each column's center. steep() gives
# solid layers throughout the columns the surface touches. A slope between the two limits gets both.
LEVEL_MIN_Z = 0.35      # minimum absolute vertical component of the normal for level()
STEEP_MAX_Z = 0.95      # exclusive upper bound for steep()
SLOPE = 0.7             # a floor's normal points up at least this much

# Route costs start with the horizontal distance traveled.
DROP_COST = 0.3
DROP_COST_PER_HEIGHT = 0.2
JUMP_COST = 1.5
EDGE_COST = 0.12        # extra fraction per neighboring column without a floor within STEP
MAX_BLOCKED_COST = 40.0  # most a place can cost extra after repeated stalls

RANGE = 7.0             # an enemy this near, with a clear line, is fought
FAR = 14.0              # one in sight this near is fired at on the way to it
MELEE = 1.0             # and this near is struck
MELEE_YAW_LIMIT = 0.5   # radians
MELEE_INTERVAL_TICKS = 20
STOP_WALKING_DISTANCE = 0.8
EYE = 0.62              # the view's point above the feet, when the camera is not read
MAX_CAMERA_DISTANCE = 1.3  # use EYE if the camera is farther from the player's feet
AIM_MIN_DISTANCE = 0.05  # minimum horizontal distance used for pitch and target width
TARGET_HALF_WIDTH = 0.28
AIM_SLACK = 0.03        # radians beyond the target's apparent half width
AIM_UP = 0.05           # aimed this far above the target's center
# Two players chasing each other can keep swapping places. Fighter.waits
# lets one pause for HOLD ticks in each cycle of WALK_FIRST + HOLD ticks.
# The pause comes first if the enemy is visible and last otherwise.
WALK_FIRST, HOLD = 300, 600
FEW_ROUNDS = 30         # With this many rounds or fewer, the player may seek ammo at its last enemy's
                        # last known position. Walking over a matching weapon can refill the player's
                        # reserve up to its limit.
AMMO_PICKUP_DISTANCE = 0.4
AMMO_SEARCH_TICKS = 300

TURN_SHARE = 0.6        # fraction of the remaining turn to make with one steer line
TRACK_READS = 3         # hold a steer line for up to this many gamepad reads in a fight or on a route
SEARCH_READS = 4        # while looking for an enemy or moving without a route
TIMING_WEIGHT = 0.2     # share of the newest sample in each pad timing estimate
READ_SAMPLE_LIMIT = 3   # cap the gap between samples when estimating how long a line lasts

NEAREST_POINTS = 25     # route points to check, starting at the last one reached
LOOKAHEAD_LIMIT = 14    # stop before this many steps ahead
IMMEDIATE_STEPS = 2     # take a jump or drop this close, or walk without checking the line
ROUTE_REUSE_TICKS = 45
ROUTE_REUSE_DISTANCE = 2.5
ROUTE_HEIGHT_WEIGHT = 0.7  # cost of vertical distance relative to horizontal when finding the nearest point
ROUTE_MAX_OFFSET = 1.6     # abandon the route beyond this weighted distance
SEEK_ANGLE = 0.7            # radians to either side of the destination without a route
SEEK_SIDE_TICKS = 60
STUCK_WINDOW_TICKS = 30
STUCK_MIN_TICKS = 20
STUCK_MIN_PROGRESS = 0.25
BLOCKED_DISTANCE_AHEAD = 0.35
BLOCKED_HEIGHT_OFFSET = 0.1
RECOVERY_JUMP_TICKS = 8
RECOVERY_SIDESTEP_TICKS = 15
RECOVERY_SIDESTEP_ANGLE = 0.9  # radians


def mesh_layer_number(height, origin):
    """Return the bit index for a world height in layers counted from origin, clamped to zero below it."""
    return max(0, int((height - origin) / LAYER))


def flat(a, b):
    """Return the horizontal distance between two points."""
    return math.hypot(a[0] - b[0], a[1] - b[1])


def distance(a, b):
    return math.sqrt(sum((x - y) ** 2 for x, y in zip(a, b)))


def turn(a):
    """An angle as the shortest turn, -pi to pi."""
    return (a + math.pi) % (2.0 * math.pi) - math.pi


class Memory:
    """A copy's memory through /proc/PID/mem, with its globals' addresses.
    Failed reads give None, or zero for word and pointer."""

    def __init__(self, pid, moved, symbols):
        self.file = open("/proc/%d/mem" % pid, "rb", buffering=0)
        self.symbols = dict((n, a + moved) for n, a in symbols.items())

    def close(self):
        self.file.close()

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
        data = self.bytes(address, 4)
        return 0 if data is None else struct.unpack("<I", data)[0]

    def pointer(self, name):
        return self.word(self.symbols[name])

    def object_address(self, headers, handle):
        """Look up the object by the low half of its handle, returning zero if the read fails."""
        return self.word(headers + HEADER_SIZE * (handle & 0xffff) + HEADER_OBJECT)


class Mesh:
    """The loaded structure's collision mesh on a grid: self.floors
    {(column x, y): [heights a player can stand at]} and self.solid
    {(column x, y): a bit for each layer something solid is in}.
    self.low is the world height of layer zero. The campaign planners in
    port/play and port/winplay set their own, close to the part they search."""

    PARTS = 4           # processes that lay a map's surfaces out side by side

    def __init__(self, memory=None):
        self.floors, self.solid, self.low = {}, {}, LAYER_ORIGIN
        self.surfaces = self.instances = 0
        if memory is None:
            return
        structure = memory.pointer("g_loaded_level_section")
        surface_groups = [(self.polygons(memory, memory.pointer("g_structure_collision_bsp")), None)]
        count, data = memory.get(structure + INSTANCES, "<iI") or (0, 0)
        sections = memory.word(structure + SECTIONS)
        polygons_by_section = {}
        for i in range(min(count, MAX_INSTANCES)):
            raw = memory.bytes(data + i * INSTANCE_SIZE, INSTANCE_SIZE)
            if raw is None:
                break
            section, = struct.unpack_from("<h", raw, INSTANCE_SECTION)
            if section < 0:
                continue
            if section not in polygons_by_section:
                polygons_by_section[section] = self.polygons(memory, sections + section * SECTION_SIZE + SECTION_MESH)
            self.instances += 1
            surface_groups.append((polygons_by_section[section], struct.unpack_from("<13f", raw)))
        self.surfaces = sum(len(polygons) for polygons, _ in surface_groups)
        self.share(surface_groups)
        self.stand()

    def share(self, surface_groups):
        """Split each (polygons, matrix) group among PARTS worker processes
        and merge their columns. Use processes (--mesh-part) because the
        runner's threads share one interpreter."""
        parts = [subprocess.Popen([sys.executable, os.path.abspath(__file__), "--mesh-part"],
                                  stdin=subprocess.PIPE, stdout=subprocess.PIPE) for _ in range(self.PARTS)]
        worker_outputs = [None] * len(parts)

        def run(i):
            worker_groups = [(polygons[i::len(parts)], matrix) for polygons, matrix in surface_groups]
            worker_outputs[i] = parts[i].communicate(pickle.dumps(worker_groups))[0]
        threads = [threading.Thread(target=run, args=(i,)) for i in range(len(parts))]
        for thread in threads:
            thread.start()
        for thread in threads:
            thread.join()
        for part, data in zip(parts, worker_outputs):
            if part.returncode or not data:
                raise RuntimeError("a part of the map's collision mesh was not laid out")
            floors, solid = pickle.loads(data)
            for key, heights in floors.items():
                self.floors.setdefault(key, []).extend(heights)
            for key, bits in solid.items():
                self.solid[key] = self.solid.get(key, 0) | bits

    @staticmethod
    def where(memory):
        """Return a key that tells one loaded map from another, or None without
        a collision mesh. It holds the addresses of the mesh and the structure
        and the mesh's first 0x40 bytes, with the counts of its parts."""
        mesh = memory.pointer("g_structure_collision_bsp")
        return (mesh, memory.pointer("g_loaded_level_section"), memory.bytes(mesh, 0x40)) if mesh else None

    @staticmethod
    def polygons(memory, mesh):
        """Return (ordered corners, outward-facing plane normal) for each mesh face."""
        blocks = {}
        for name, at, size in (("planes", MESH_PLANES, 16), ("faces", MESH_FACES, 8), ("edges", MESH_EDGES, 12),
                               ("vertices", MESH_VERTICES, 16)):
            count, data = memory.get(mesh + at, "<iI") or (0, 0)
            blocks[name] = (memory.bytes(data, count * size) if 0 < count < MESH_RECORD_LIMIT else b"") or b""
        planes = list(struct.iter_unpack("<4f", blocks["planes"]))
        faces = list(struct.iter_unpack("<hHBBh", blocks["faces"]))
        edges = list(struct.iter_unpack("<4H2h", blocks["edges"]))
        points = [v[:3] for v in struct.iter_unpack("<4f", blocks["vertices"])]
        out = []
        for index, (plane, first, _, _, _) in enumerate(faces):
            up = planes[plane & PLANE_INDEX_MASK]
            normal = [-n for n in up[:3]] if plane & PLANE_REVERSE_NORMAL else list(up[:3])
            corners, edge = [], first
            for _ in range(MAX_FACE_EDGES):
                a, b, next_a, next_b, face_a, face_b = edges[edge]
                reverse = (face_b & 0xffff) == index
                corners.append(points[b if reverse else a])
                edge = next_b if reverse else next_a
                if edge == first:
                    break
            if len(corners) >= 3:
                out.append((corners, normal))
        return out

    def lay(self, polygons, matrix):
        """Apply the instance transform, if any, and mark columns according to each surface's slope."""
        for corners, normal in polygons:
            if matrix is not None:
                scale, forward, left, up, position = matrix[0], matrix[1:4], matrix[4:7], matrix[7:10], matrix[10:13]
                corners = [[position[k] + scale * (forward[k] * c[0] + left[k] * c[1] + up[k] * c[2]) for k in range(3)]
                           for c in corners]
                normal = [forward[k] * normal[0] + left[k] * normal[1] + up[k] * normal[2] for k in range(3)]
            vertical = abs(normal[2])
            if vertical >= LEVEL_MIN_Z:
                self.level(corners, normal)
            if vertical < STEEP_MAX_Z:
                self.steep(corners)

    def level(self, corners, normal):
        """Mark a flat or sloping surface (convex) in each column whose middle
        it covers. The layer at its height there is solid. The height is also
        a floor if the surface's normal points up at least SLOPE."""
        nx, ny, nz = normal
        d = nx * corners[0][0] + ny * corners[0][1] + nz * corners[0][2]
        xs = [c[0] for c in corners]
        floor, solid, floors, low = math.floor, self.solid, self.floors, self.low
        for ix in range(int(floor(min(xs) / CELL)), int(floor(max(xs) / CELL)) + 1):
            px = (ix + 0.5) * CELL
            ys = []
            for a, b in zip(corners, corners[1:] + corners[:1]):
                if (a[0] <= px) != (b[0] <= px):
                    ys.append(a[1] + (px - a[0]) * (b[1] - a[1]) / (b[0] - a[0]))
            if not ys:
                continue
            for iy in range(int(math.ceil((min(ys) - FLOOR_EDGE_MARGIN) / CELL - 0.5)),
                            int(floor((max(ys) + FLOOR_EDGE_MARGIN) / CELL - 0.5)) + 1):
                z = (d - nx * px - ny * (iy + 0.5) * CELL) / nz
                key = (ix, iy)
                solid[key] = solid.get(key, 0) | 1 << mesh_layer_number(z, low)
                if nz >= SLOPE:
                    floors.setdefault(key, []).append(z)

    def steep(self, corners):
        """Mark a steep surface (convex) as solid in each column it touches:
        every layer from 0.06 below its lowest point there to its highest."""
        solid = self.solid
        for ix, piece in self.cut(corners, 0):
            for iy, part in self.cut(piece, 1):
                zs = [c[2] for c in part]
                solid[(ix, iy)] = solid.get((ix, iy), 0) | self.layers(min(zs) - 0.06, max(zs))

    @staticmethod
    def cut(points, k):
        """[(column, the part of the convex POINTS in it)] along axis K."""
        values = [p[k] for p in points]
        first = int(math.floor((min(values) + COLUMN_BOUNDARY_INSET) / CELL))
        last = max(first, int(math.floor((max(values) - COLUMN_BOUNDARY_INSET) / CELL)))
        out = []
        for column in range(first, last):
            at = (column + 1) * CELL
            under, over = [], []
            a = points[-1]
            for b in points:
                if (a[k] < at) != (b[k] < at):
                    s = (at - a[k]) / (b[k] - a[k])
                    c = (a[0] + s * (b[0] - a[0]), a[1] + s * (b[1] - a[1]), a[2] + s * (b[2] - a[2]))
                    under.append(c)
                    over.append(c)
                (under if b[k] < at else over).append(b)
                a = b
            if under:
                out.append((column, under))
            if not over:
                return out
            points = over
        out.append((last, points))
        return out

    def layers(self, low, high):
        """The bits of the layers from height LOW to HIGH."""
        a, b = mesh_layer_number(low, self.low), mesh_layer_number(high, self.low)
        return ((1 << (b - a + 1)) - 1) << a if b >= a else 0

    def body(self, x, y, z):
        """Whether a player standing at height Z in column X, Y touches
        something solid (its own column and the four beside it)."""
        bits = self.layers(z + STEP + STEP_MARGIN, z + HEAD)
        solid = self.solid
        return bool((solid.get((x, y), 0) | solid.get((x + 1, y), 0) | solid.get((x - 1, y), 0) |
                     solid.get((x, y + 1), 0) | solid.get((x, y - 1), 0)) & bits)

    def stand(self):
        """Keep in self.floors only the heights a player fits on, and drop the
        columns left without one. Heights less than 0.15 apart count as one,
        the higher."""
        for (x, y), heights in list(self.floors.items()):
            kept = []
            for z in sorted(heights):
                if kept and z - kept[-1] < 0.15:
                    kept[-1] = z
                else:
                    kept.append(z)
            kept = [z for z in kept if not self.body(x, y, z)]
            if kept:
                self.floors[(x, y)] = kept
            else:
                del self.floors[(x, y)]

    def clear(self, a, b, ends=0.35):
        """Whether the line from point A to B passes nothing solid (its
        ends left out)."""
        d = distance(a, b)
        if d <= 2.0 * ends:
            return True
        n = int((d - 2.0 * ends) / (LAYER * 0.9)) + 1
        for i in range(n + 1):
            s = (ends + (d - 2.0 * ends) * i / n) / d
            x, y, z = (a[k] + s * (b[k] - a[k]) for k in range(3))
            column = (math.floor(x / CELL), math.floor(y / CELL))
            if self.solid.get(column, 0) >> mesh_layer_number(z, self.low) & 1:
                return False
        return True


AROUND = [(dx, dy, math.hypot(dx, dy)) for dx in (-1, 0, 1) for dy in (-1, 0, 1) if dx or dy]


class Ways:
    """Ways over a Mesh. A place is (column x, y, which of its floors). A
    place that blocked a player costs more from then on (self.worse)."""

    def __init__(self, mesh):
        self.mesh = mesh
        self.near = {}          # place -> [(place, cost, "walk", "drop" or "jump")]
        self.tight = {}         # place -> how many of the eight columns round it have no floor level with it (edge)
        self.worse = {}

    def height(self, place):
        return self.mesh.floors[place[:2]][place[2]]

    def point(self, place):
        return ((place[0] + 0.5) * CELL, (place[1] + 0.5) * CELL, self.height(place))

    def place(self, point, reach=4):
        """Find a floor within reach columns of point, from 0.5 above it
        to 3.0 below it. Return the place with the lowest distance cost,
        or None if no floor qualifies."""
        x, y = int(math.floor(point[0] / CELL)), int(math.floor(point[1] / CELL))
        best = None
        for dx in range(-reach, reach + 1):
            for dy in range(-reach, reach + 1):
                for i, z in enumerate(self.mesh.floors.get((x + dx, y + dy), ())):
                    down = point[2] - z
                    if -0.5 <= down <= 3.0:
                        cost = math.hypot(dx, dy) * CELL + abs(down) * (1.0 if down < 0.5 else 0.6)
                        if best is None or cost < best[0]:
                            best = (cost, (x + dx, y + dy, i))
        return best[1] if best else None

    def edge(self, place):
        """Count the eight neighboring columns that lack a floor within
        STEP of this place's height."""
        missing_neighbors = self.tight.get(place)
        if missing_neighbors is None:
            z = self.height(place)
            missing_neighbors = 0
            for dx, dy, _ in AROUND:
                if not any(abs(h - z) <= STEP for h in self.mesh.floors.get((place[0] + dx, place[1] + dy), ())):
                    missing_neighbors += 1
            self.tight[place] = missing_neighbors
        return missing_neighbors

    def steps(self, place):
        """Return the reachable places, each with its cost and the move that reaches it."""
        moves = self.near.get(place)
        if moves is not None:
            return moves
        moves = []
        mesh, floors = self.mesh, self.mesh.floors
        x, y, z = place[0], place[1], self.height(place)
        for dx, dy, length in AROUND:
            level = False
            for i, h in enumerate(floors.get((x + dx, y + dy), ())):
                if abs(h - z) <= STEP:
                    moves.append(((x + dx, y + dy, i), length * CELL, "walk"))
                    level = True
            if level:
                continue
            # over an edge: down, or up with a jump, within three columns
            for k in (1, 2, 3):
                column = (x + dx * k, y + dy * k)
                for i, h in enumerate(floors.get(column, ())):
                    if STEP < z - h <= DROP:
                        free = mesh.layers(h + STEP, z + HEAD)
                        if not mesh.solid.get(column, 0) & free and all(
                                not mesh.solid.get((x + dx * j, y + dy * j), 0) &
                                mesh.layers(z + DROP_CLEARANCE_START, z + HEAD)
                                for j in range(1, k)):
                            cost = length * k * CELL + DROP_COST + DROP_COST_PER_HEIGHT * (z - h)
                            moves.append(((column[0], column[1], i), cost, "drop"))
                    elif STEP < h - z <= JUMP:
                        if all(not mesh.solid.get((x + dx * j, y + dy * j), 0) &
                               mesh.layers(h + JUMP_CLEARANCE_START, h + HEAD)
                               for j in range(0, k + 1)):
                            moves.append(((column[0], column[1], i), length * k * CELL + JUMP_COST, "jump"))
        self.near[place] = moves
        return moves

    def way(self, start, goal, most=60000):
        """Find a way from START to GOAL: [(place, how it is reached)], with
        both of them in it. Return None if either is None, if there is no way,
        or if none was found after MOST places."""
        if start is None or goal is None:
            return None
        goal_point = self.point(goal)

        def left(p):
            return flat(self.point(p), goal_point)

        came = {start: (None, None)}
        cost = {start: 0.0}
        heap = [(left(start), start)]
        done = set()
        while heap and len(done) < most:
            _, place = heapq.heappop(heap)
            if place in done:
                continue
            if place == goal:
                out = []
                while place is not None:
                    before, how = came[place]
                    out.append((place, how))
                    place = before
                return out[::-1]
            done.add(place)
            for other, length, how in self.steps(place):
                if other in done:
                    continue
                c = cost[place] + length * (1.0 + EDGE_COST * self.edge(other)) + self.worse.get(other, 0.0)
                if c < cost.get(other, 1e9):
                    cost[other] = c
                    came[other] = (place, how)
                    heapq.heappush(heap, (c + left(other), other))
        return None

    def straight(self, a, b):
        """Whether the flat line from place A to B stays on floors, a step
        apart at most."""
        pa, pb = self.point(a), self.point(b)
        n = int(flat(pa, pb) / (CELL * 0.5)) + 1
        z = pa[2]
        for i in range(1, n + 1):
            x, y = (pa[k] + (pb[k] - pa[k]) * i / n for k in range(2))
            on = [h for h in self.mesh.floors.get((int(math.floor(x / CELL)), int(math.floor(y / CELL))), ())
                  if abs(h - z) <= STEP]
            if not on:
                return False
            z = min(on, key=lambda h: abs(h - z))
        return abs(z - pb[2]) <= STEP

    def blocked(self, point, by=4.0, reach=1):
        """Add BY to the route cost near a point that held the player, up to 40 per place.
        Only floors within 0.5 of the chosen floor's height count."""
        at = self.place(point, 2)
        if at is None:
            return
        z = self.height(at)
        for dx in range(-reach, reach + 1):
            for dy in range(-reach, reach + 1):
                for i, h in enumerate(self.mesh.floors.get((at[0] + dx, at[1] + dy), ())):
                    if abs(h - z) <= 0.5:
                        key = (at[0] + dx, at[1] + dy, i)
                        self.worse[key] = min(MAX_BLOCKED_COST, self.worse.get(key, 0.0) + by)


# The view's turn a tick at each deflection of the right stick, across and
# up (radians a game tick, a full stick 1.0), as measured in a run on two
# copies: the stick held for six reads of the gamepad, about twelve ticks,
# and the view read before and after. Fighter.look picks the deflection for
# the turn it wants.
LOOK_ACROSS = ((0.30, 0.0027), (0.45, 0.02), (0.60, 0.036), (0.75, 0.10), (0.90, 0.43), (1.0, 0.6))
LOOK_UP = ((0.30, 0.001), (0.45, 0.0075), (0.60, 0.018), (0.75, 0.045), (0.90, 0.12), (1.0, 0.2))


class Player:
    """What a copy's memory says of one player now. AT is where its unit
    stands, CENTER the unit's center and BODY its body vitality, which is
    above 0 while it lives. Without a unit that can be read, UNIT is -1 and
    AT and CENTER are None."""

    def __init__(self, index, unit, at, center, body):
        self.index, self.unit, self.at, self.center = index, unit, at, center
        self.body = body


class Fighter:
    """One copy's player, steered through its pad file. WAYS_BY_MAP keeps the
    Ways of each map already worked out, by Mesh.where's key: the copies of
    a run hold the same map at the same places, so one does for all."""

    WAYS_BY_MAP = {}
    MESH_LOCK = threading.Lock()
    FIRING = []                     # the run's fighters that fire

    def __init__(self, copy, symbols, pad_file, log=None, fires=True):
        self.copy, self.symbols, self.pad_file, self.fires = copy, symbols, pad_file, fires
        self.log = log or (lambda t, text: None)
        self.memory = None
        self.tick = None
        self.ticks_a_read, self.reads_a_line = 2.0, 1.5     # first guesses, which new_read corrects
        self.me = None              # the local player's index
        self.players = {}
        self.limits = None          # (the score to win, the time limit in seconds)
        self.way_at = 0             # index of the last route point reached or approached
        self.way_made = -1e9        # tick when the route was last computed
        self.side = 1
        self.rounds = None          # the rounds its weapons hold
        self.games = []             # a record of each game (begin)
        self.active = False
        self.quiet = 0              # the tick of the last fight within RANGE, or of this life's begin
        self.reset_game()
        if fires:
            Fighter.FIRING.append(self)

    # ---- a game's begin and end

    def reset_game(self):
        """Clear the route, targets and counters for a new game, keeping the pad timing estimates."""
        self.ways = None
        self.way = None             # current route as [(place, how reached)], ending at the goal
        self.reads = None
        self.scores = {}            # player -> score
        self.track = []             # recent (tick, world position) samples for detecting stalls
        self.alive = False
        self.trigger_lines = self.melee_lines = self.deaths = self.stuck = self.lines = 0
        self.jump_until = self.side_until = self.strike_after = -1
        self.target = None          # the enemy fought last: (its unit, where it stood)
        self.fell = None            # (last known world position of the enemy, tick when it disappeared)

    def begin(self):
        """Start a new game record and turn steering on."""
        self.games.append({"limits": None, "events": [], "ended": None, "deaths": 0, "trigger_lines": 0,
                           "melee_lines": 0, "stuck": 0, "lines": 0})
        self.reset_game()
        self.active = True

    def stop(self):
        """Stop steering and close the copy's memory file."""
        self.active = False
        if self.memory is not None:
            self.memory.close()
            self.memory = None

    def run(self, start, proc, every=0.012):
        """The copy's thread: a step every few milliseconds while a game is on. What
        goes wrong in a step ends the steering, not the run."""
        while proc.poll() is None:
            if self.active:
                try:
                    self.step(time.time() - start)
                except Exception as e:                  # noqa: the game goes on without it
                    self.active = False
                    self.note(time.time() - start, None, "the steering stopped: %s: %s" % (type(e).__name__, e))
            time.sleep(every if self.active else 0.2)

    def note(self, t, tick, text):
        if self.games:
            self.games[-1]["events"].append((t, tick, text))
        self.log(t, text if tick is None else "tick %d: %s" % (tick, text))

    def round_over(self, t, tick):
        """Records when the round ended, the scores and whether anyone reached
        the score needed to win. The fighter sends no more steer lines for this game."""
        game = self.games[-1]
        if game["ended"] is None:
            best = max(self.scores.values()) if self.scores else None
            limit = self.limits[0] if self.limits else 0
            game["ended"] = "the round over at tick %d, the scores %s: %s" % (
                tick, self.score_text(), "a player has the %d to win" % limit
                if limit and best is not None and best >= limit else "nobody has the %s to win" % (limit or "-"))
            self.note(t, tick, game["ended"])

    # ---- what the copy shows

    def open(self):
        where = self.copy.memory()
        if where is None:
            return False
        if self.memory is None:
            self.memory = Memory(where[0], where[1], self.symbols)
        return True

    def player(self, index, data):
        m = self.memory
        raw = m.bytes(data + index * PLAYER_SIZE, PLAYER_UNIT + 4)
        # (a record starts with its salt, which is 0 in a free place: include/base/data_array.h)
        if raw is None or raw[:2] == b"\0\0":
            return None
        unit, = struct.unpack_from("<i", raw, PLAYER_UNIT)
        if unit == -1:
            return Player(index, -1, None, None, 0.0)
        headers = m.word(m.pointer("g_object_headers") + POOL_DATA)
        obj = m.object_address(headers, unit)
        # Require the full pair of vitality fields even though only body vitality decides who lives.
        raw = m.bytes(obj, OBJECT_BODY + 8) if obj else None
        if raw is None:
            return Player(index, -1, None, None, 0.0)
        body, = struct.unpack_from("<f", raw, OBJECT_BODY)
        return Player(index, unit, struct.unpack_from("<3f", raw, OBJECT_POSITION),
                      struct.unpack_from("<3f", raw, OBJECT_CENTER), body)

    def look_round(self):
        """Read the players, scores, view and local player's ammunition.
        Return False if the player pool or its data is missing, the pool's
        high-water mark exceeds SCORE_PLAYERS, the local player handle is
        0xffffffff or the view angles are missing or invalid.
        Otherwise return True, even if no player record is readable or the
        local player has no unit."""
        m = self.memory
        pool = m.pointer("g_player_records")
        if not pool:
            return False
        high, data = m.word(pool + POOL_HIGH_WATER), m.word(pool + POOL_DATA)
        local = m.pointer("g_local_player_assignments")
        me = m.word(local + FIRST_LOCAL_PLAYER) if local else 0xffffffff
        if not data or high > SCORE_PLAYERS or me == 0xffffffff:
            return False
        self.me = me & 0xffff
        players = {}
        for i in range(high):
            player = self.player(i, data)
            if player is not None:
                players[i] = player
        self.players = players
        engine, options = m.pointer("g_multiplayer_match_state"), m.pointer("g_current_game")
        raw = m.bytes(engine + SCORES, SCORE_SIZE * SCORE_PLAYERS) if engine else None
        if raw:
            self.scores = dict((i, struct.unpack_from("<h", raw, i * SCORE_SIZE)[0]) for i in self.players)
        self.limits = m.get(options + OPTIONS_SCORE, "<2i") if options else None
        control = m.pointer("g_player_control_globals")
        facing = m.get(control + CONTROL_ENTRY + CONTROL_FACING, "<2f") if control else None
        if facing is None or not all(math.isfinite(a) for a in facing):
            return False
        self.yaw, self.pitch = facing
        mine = self.players.get(self.me)
        if mine is None or mine.at is None:
            return True
        eye = m.get(m.symbols["g_render_view_storage"], "<3f")
        if eye is None or not all(math.isfinite(a) for a in eye) or distance(eye, mine.at) > MAX_CAMERA_DISTANCE:
            eye = (mine.at[0], mine.at[1], mine.at[2] + EYE)
        self.eye = eye
        self.rounds = 0
        headers = m.word(m.pointer("g_object_headers") + POOL_DATA)
        for weapon in m.get(m.object_address(headers, mine.unit) + UNIT_WEAPONS, "<4i") or ():
            if weapon != -1:
                held = m.get(m.object_address(headers, weapon) + WEAPON_ROUNDS, "<2h")
                self.rounds += sum(held) if held else 0
        return True

    def map_ways(self, t):
        """The Ways of the loaded map, worked out once for all the copies."""
        key = Mesh.where(self.memory)
        if key is None:
            return None
        with Fighter.MESH_LOCK:
            if key not in Fighter.WAYS_BY_MAP:
                began = time.time()
                mesh = Mesh(self.memory)
                Fighter.WAYS_BY_MAP[key] = Ways(mesh)
                self.note(t, None, "the map's collision mesh: %d surfaces (%d placed instances), %d places a player "
                          "can stand at, worked out in %.1f s" % (
                              mesh.surfaces, mesh.instances, sum(len(v) for v in mesh.floors.values()),
                              time.time() - began))
        return Fighter.WAYS_BY_MAP[key]

    # ---- what it does

    def steer(self, reads, buttons=(), left=(0.0, 0.0), right=(0.0, 0.0)):
        line = "steer %d" % reads + "".join(" " + b for b in buttons)
        for name, (x, y) in (("left", left), ("right", right)):
            if x or y:
                line += " %s %.3f %.3f" % (name, max(-1.0, min(1.0, x)), max(-1.0, min(1.0, y)))
        with open(self.pad_file, "a") as f:
            f.write(line + "\n")
        self.lines += 1

    def look(self, yaw, pitch):
        """Return the right-stick deflection for TURN_SHARE of the turn
        toward yaw and pitch. Estimate how many ticks the command
        lasts from recent pad reads to avoid overshooting."""
        want_x, want_y = turn(yaw - self.yaw) * TURN_SHARE, (pitch - self.pitch) * TURN_SHARE
        ticks = max(1.0, self.ticks_a_read * self.reads_a_line)

        def deflection(want, curve):
            rate = abs(want) / ticks
            if rate < curve[0][1] * 0.5:
                return 0.0
            before = curve[0]
            stick_position = curve[0][0]
            for point in curve[1:]:
                if rate <= point[1]:
                    stick_position = before[0] + (point[0] - before[0]) * max(0.0, rate - before[1]) / (point[1] - before[1])
                    break
                before = point
                stick_position = 1.0
            return math.copysign(stick_position, want)
        # (a turn to the left is a rise of the yaw)
        return (-deflection(want_x, LOOK_ACROSS), deflection(want_y, LOOK_UP))

    def walk(self, yaw):
        """The left stick that walks toward YAW, whatever the view."""
        d = turn(yaw - self.yaw)
        return (-math.sin(d), math.cos(d))

    def enemies(self):
        mine = self.players[self.me]
        out = [p for i, p in self.players.items() if i != self.me and p.at is not None and p.body > 0.0]
        if not self.fires:          # one that does not fire walks to those that do (every copy has the same indexes)
            firing = [f.me for f in Fighter.FIRING]
            out = [p for p in out if p.index in firing]
        return sorted(out, key=lambda p: distance(p.at, mine.at))

    def new_read(self):
        """Whether the game has read the pad since the last look; takes the
        game's tick, and how fast both go."""
        m = self.memory
        reads = m.word(m.symbols["menu_pad_reads"])
        if reads == self.reads:
            return False
        clock = m.pointer("g_game_time_globals")
        tick, = (m.get(clock + GAME_TIME_FIELD, "<i") if clock else None) or (0,)
        if self.reads is not None and reads > self.reads and tick >= self.tick:
            elapsed_reads = reads - self.reads
            self.ticks_a_read += TIMING_WEIGHT * ((tick - self.tick) / float(elapsed_reads) - self.ticks_a_read)
            self.reads_a_line += TIMING_WEIGHT * (min(READ_SAMPLE_LIMIT, elapsed_reads) - self.reads_a_line)
        self.reads, self.tick = reads, tick
        return True

    def round_goes_on(self, t, scores):
        """Return True while the round is in play. Update the game record
        and note when the round ends. Until the end is recorded, compare
        the current scores with SCORES from the last look. Log changes
        unless SCORES is empty and all the current scores are zero."""
        m = self.memory
        game = self.games[-1] if self.games else None
        engine = m.pointer("g_multiplayer_match_state")
        state, = (m.get(engine + ROUND_STATE, "<h") if engine else None) or (None,)
        finish, = (m.get(engine + REQUESTED_ROUND_STATE, "<i") if engine else None) or (None,)
        if game is not None and game["ended"] is not None:
            return False                    # the copy is on its way out of the map
        if game is not None:
            game.update(limits=self.limits, deaths=self.deaths, stuck=self.stuck, lines=self.lines,
                        trigger_lines=self.trigger_lines, melee_lines=self.melee_lines)
        if self.scores != scores and (any(self.scores.values()) or scores):
            self.note(t, self.tick, "the scores (player: score): %s" % self.score_text())
        if state != ROUND_PLAYED or finish == FINISHED:
            if game is not None and game.get("seen"):
                self.round_over(t, self.tick)
            return False
        if game is not None:
            game["seen"] = True
        return True

    def lives(self):
        """Whether this copy's player lives; counts its deaths."""
        mine = self.players.get(self.me)
        alive = mine is not None and mine.at is not None and mine.body > 0.0
        if self.alive and not alive:
            self.deaths += 1
        if alive and not self.alive:
            self.quiet = self.tick
        self.alive = alive
        if not alive:
            self.way, self.track = None, []
        return alive

    def wants_rounds(self, foes):
        """Whether the player walks to where it last saw its enemy, for the rounds
        there. It has few, and the nearest foe is out of sight or far enough away.
        Also keeps that place: self.fell is set when the enemy fought last is no
        longer among FOES. It is cleared once the player is there, has more
        than FEW_ROUNDS rounds or more than AMMO_SEARCH_TICKS pass since
        the enemy disappears."""
        mine = self.players[self.me]
        if self.target is not None and not any(p.unit == self.target[0] for p in foes):
            self.fell, self.target = (self.target[1], self.tick), None
        if self.fell is not None and (distance(self.fell[0], mine.at) < AMMO_PICKUP_DISTANCE or
                                      self.tick - self.fell[1] > AMMO_SEARCH_TICKS or self.rounds > FEW_ROUNDS):
            self.fell = None
        return self.fell is not None and not (
            foes and self.sees(foes[0]) and distance(foes[0].at, mine.at) <= MELEE * 3)

    def step(self, t):
        """One look, and at most one line of the pad file when the game has read
        the pad since the last."""
        if not self.open() or not self.new_read():
            return
        scores = dict(self.scores)
        if not self.look_round() or not self.round_goes_on(t, scores) or not self.lives():
            return
        if self.ways is None:
            self.ways = self.map_ways(t)
            if self.ways is None:
                return
        foes = self.enemies()
        if self.wants_rounds(foes):
            self.go(self.fell[0])
            return
        if not foes:
            self.stand()
            return
        foe = next((p for p in foes if self.sees(p)), foes[0])
        if self.sees(foe) and distance(foe.at, self.players[self.me].at) <= RANGE:
            self.quiet = self.tick
            self.fight(foe)
        elif self.waits(foe):
            self.fight(foe, stay=True)
        else:
            self.go(foe.at, foe)

    def waits(self, foe):
        """Return True when this player should pause its pursuit now.
        Only a player that fires waits. If both fire, the player with
        the lower index waits. It waits for HOLD ticks at the start of
        the cycle if it sees the enemy and at the end otherwise."""
        if not self.fires or (foe.index < self.me and foe.index in [f.me for f in Fighter.FIRING]):
            return False
        since = (self.tick - self.quiet) % (WALK_FIRST + HOLD)
        return since < HOLD if self.sees(foe) else since >= WALK_FIRST

    def score_text(self):
        return ", ".join("%d: %d" % (i, s) for i, s in sorted(self.scores.items()))

    def stand(self):
        """Stand still and look around for an enemy."""
        self.way = None
        yaw = self.yaw + 0.4
        self.steer(SEARCH_READS, right=self.look(yaw, 0.0))

    def sees(self, foe):
        head = (foe.at[0], foe.at[1], foe.at[2] + 0.5)
        return self.ways.mesh.clear(self.eye, head)

    def aim(self, foe):
        """Return (yaw, pitch, whether to fire). Firing requires permission,
        close enough aim, a clear line of sight and a target within FAR."""
        at = (foe.center[0], foe.center[1], foe.center[2] + AIM_UP)
        d = max(AIM_MIN_DISTANCE, flat(at, self.eye))
        yaw = math.atan2(at[1] - self.eye[1], at[0] - self.eye[0])
        pitch = math.atan2(at[2] - self.eye[2], d)
        off = math.hypot(turn(yaw - self.yaw), pitch - self.pitch)
        return yaw, pitch, (self.fires and off < math.atan2(TARGET_HALF_WIDTH, d) + AIM_SLACK
                            and self.sees(foe) and d <= FAR)

    def fight(self, foe, stay=False):
        """Aim at the enemy and strike or fire when possible.
        A strike takes priority over a shot. Walk toward the enemy
        until close unless stay is True."""
        self.way = None
        mine = self.players[self.me]
        away = distance(foe.at, mine.at)
        yaw, pitch, on = self.aim(foe)
        if not stay or on:
            self.target = (foe.unit, foe.at)
        buttons = []
        if (self.fires and away <= MELEE and abs(turn(yaw - self.yaw)) < MELEE_YAW_LIMIT
                and self.tick >= self.strike_after):
            buttons.append("b-button")
            self.melee_lines += 1
            self.strike_after = self.tick + MELEE_INTERVAL_TICKS
        elif on:
            buttons.append("right-trigger")
            self.trigger_lines += 1
        left = (0.0, 0.0)
        if away > STOP_WALKING_DISTANCE and not stay:
            left = self.walk(math.atan2(foe.at[1] - mine.at[1], foe.at[0] - mine.at[0]))
        self.steer(TRACK_READS, buttons, left, self.look(yaw, pitch))

    def find_way(self, there):
        """Return True if self.way holds a route the player can use.
        Reuse a route up to 45 ticks old if the destination still has
        a nearby floor and the route ends within 2.5 horizontal units
        of the destination. Otherwise find a new route and reset the
        player's position along it. Return False if no route is found."""
        mine, ways, old = self.players[self.me], self.ways, self.way
        goal = ways.place(there)
        if old is not None and self.tick - self.way_made <= ROUTE_REUSE_TICKS and goal is not None and \
                flat(ways.point(old[-1][0]), there) <= ROUTE_REUSE_DISTANCE:
            return True
        self.way, self.way_at = ways.way(ways.place(mine.at), goal), 0
        self.way_made = self.tick
        return self.way is not None

    def seek(self, there):
        """With no way to THERE: toward it all the same, now on one side and
        now on the other."""
        mine = self.players[self.me]
        yaw = math.atan2(there[1] - mine.at[1], there[0] - mine.at[0]) + SEEK_ANGLE * self.side
        if self.tick >= self.side_until:
            self.side, self.side_until = -self.side, self.tick + SEEK_SIDE_TICKS
        self.steer(SEARCH_READS, (), self.walk(yaw), self.look(yaw, 0.0))

    def next_place(self):
        """Return the next point to steer toward and whether to jump.
        If the player is too far off the route, use it for this move
        and clear the saved route so the next move needs a new one."""
        mine, ways, way = self.players[self.me], self.ways, self.way
        off = None
        for i in range(self.way_at, min(len(way), self.way_at + NEAREST_POINTS)):
            p = ways.point(way[i][0])
            d = flat(p, mine.at) + ROUTE_HEIGHT_WEIGHT * abs(p[2] - mine.at[2])
            if off is None or d <= off:
                off, here = d, i
        self.way_at = here
        if off > ROUTE_MAX_OFFSET:
            self.way = None
        ahead, jump = min(here + 1, len(way) - 1), False
        for i in range(here + 1, min(len(way), here + LOOKAHEAD_LIMIT)):
            if way[i][1] != "walk":
                if i <= here + IMMEDIATE_STEPS:
                    ahead, jump = i, way[i][1] == "jump"
                break
            if i <= here + IMMEDIATE_STEPS or ways.straight(way[here][0], way[i][0]):
                ahead = i
        return ways.point(way[ahead][0]), jump

    def get_free(self, yaw):
        """A player held in place on its walk toward YAW jumps, and the places
        ahead cost more from then on."""
        mine = self.players[self.me]
        self.track = [(k, p) for k, p in self.track if self.tick - k <= STUCK_WINDOW_TICKS] + [(self.tick, mine.at)]
        since, start = self.track[0]
        if self.tick - since < STUCK_MIN_TICKS or distance(start, mine.at) >= STUCK_MIN_PROGRESS:
            return
        self.stuck += 1
        self.ways.blocked((mine.at[0] + BLOCKED_DISTANCE_AHEAD * math.cos(yaw),
                           mine.at[1] + BLOCKED_DISTANCE_AHEAD * math.sin(yaw),
                           mine.at[2] + BLOCKED_HEIGHT_OFFSET))
        self.jump_until = self.tick + RECOVERY_JUMP_TICKS
        self.side_until = self.tick + RECOVERY_SIDESTEP_TICKS
        self.side = -self.side
        self.track, self.way = [], None

    def go(self, there, foe=None):
        """Steer toward there and aim at a visible foe along the route.
        Fire when aim permits. If no route is available, steer toward
        the destination from alternating sides instead."""
        if not self.find_way(there):
            self.seek(there)
            return
        mine = self.players[self.me]
        to, jump = self.next_place()
        yaw = math.atan2(to[1] - mine.at[1], to[0] - mine.at[0])
        self.get_free(yaw)
        buttons = ["a-button"] if jump or self.tick < self.jump_until else []
        # (the second time it is held in place, and every third time after that, it also walks to one side for a while)
        push = yaw + (RECOVERY_SIDESTEP_ANGLE * self.side if self.tick < self.side_until and self.stuck % 3 == 2 else 0.0)
        # the view: along the way, or on the enemy when it is in sight
        view, tilt = yaw, 0.0
        if foe is not None and self.sees(foe):
            view, tilt, on = self.aim(foe)
            if on:
                self.target = (foe.unit, foe.at)
                buttons.append("right-trigger")
                self.trigger_lines += 1
        self.steer(TRACK_READS, buttons, self.walk(push), self.look(view, tilt))


def mesh_part():
    """--mesh-part: lays out the surfaces its standard input holds and
    gives the floors and the solid layers back (Mesh.share)."""
    mesh = Mesh()
    for polygons, matrix in pickle.load(sys.stdin.buffer):
        mesh.lay(polygons, matrix)
    pickle.dump((mesh.floors, mesh.solid), sys.stdout.buffer, pickle.HIGHEST_PROTOCOL)


if __name__ == "__main__" and sys.argv[1:] == ["--mesh-part"]:
    mesh_part()
