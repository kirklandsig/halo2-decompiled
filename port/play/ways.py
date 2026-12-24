#!/usr/bin/env python3
"""Plans ways over a level's floors for drive.py's HINTS, before any run has been there.

It reads the user's own map file in place, as the game lays it out in memory: the level's trigger volumes, its
placed machines, and one structure's collision mesh. The mesh is laid out on a grid by port/online/menu_fight.py
and the cheapest way between two places is printed in the start's frame, as HINTS has them
(x forward, y left, z from the start's floor). A machine that carries a floor (the big gun of the third level, whose
arm is the only way over a gap) is not in the structure's mesh: --machines adds such shapes, each with its parts
where the model first has them.

It prints numbers only, never a name out of the file, and writes nothing.

    python3 port/play/ways.py --data FOLDER --volumes 52 --structure 3 --region=-72,2,-100,-25,-32,-2 \\
        --machines 0 -- -7.7,-67.1,-13.0 -41.0,-53.8,-12.0
    ... --list          the machines in the region: their number, type, script object number, place and size, and
                        which are set not to open by themselves
    ... --weapons       the weapons the level keeps in the region: their number, type, script object number and place
                        (drive.py's ARMS)
    ... --boxes 21,26   those trigger volumes' corners and heights
"""

import argparse
import glob
import math
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(1, os.path.join(os.path.dirname(HERE), "online"))
sys.dont_write_bytecode = True      # (no compiled copies left in the folders it reads from)
import drive          # noqa: E402
import menu_fight     # noqa: E402

# the map file's header (include/map_tags_and_load_progress.h, s_cache_header): where the tags are in the file, the size of
# their two parts, and the size of the memory they are read into, the second part at its end
TAG_PLACE = 0x10
TAGS_HEADER = 0x20      # the tags' own header; its first word points just past it
INSTANCE = 16           # a tag's entry: its group, its number, its address, its size
# the scenario's lists (count, address): the machines, their types, the trigger volumes, the structures
# (src/scenario_structure_change.cpp), and the sizes of an entry of each
MACHINES, MACHINE_SIZE, TYPES, TYPE_SIZE = 0xa8, 0x48, 0xb0, 0x28
WEAPONS, WEAPON_SIZE = 0x90, 0x54       # (a placed one begins as a machine does: type, script object, flags, place)
VOLUMES, VOLUME_SIZE = 0x108, 0x44
STRUCTURES, STRUCTURE_SIZE = 0x210, 0x44
# a model's nodes: each one's parent, place and turn at rest (src/object_transforms.cpp reads the parents there)
NODES, NODE_SIZE = 0x78, 0x5c
# a step this high is walked up (a slope of 45 degrees rises 0.28 from one column to the next across a corner), and
# what is solid below this height over a floor is taken for the slope's own next column
STEP, CLEAR = 0.36, 0.52


class MapFile:
    """A map file read as the game's memory: its tags at their own addresses, and one structure at its own."""

    def __init__(self, path):
        self.file = open(path, "rb", buffering=0)
        place, first, second, whole = struct.unpack("<4I", self.at(TAG_PLACE, 16))
        self.base = struct.unpack("<I", self.at(place, 4))[0] - TAGS_HEADER
        self.parts = [(self.base, first, place), (self.base + whole - second, second, place + first)]
        _, _, self.instances, scenario = struct.unpack("<IiIi", self.bytes(self.base, 16))
        self.scenario = self.word(self.instances + (scenario & 0xffff) * INSTANCE + 8)
        self.symbols = {}

    def close(self):
        self.file.close()

    def at(self, place, size):
        self.file.seek(place)
        return self.file.read(size)

    def bytes(self, address, size):
        for base, length, place in reversed(self.parts):
            if base <= address and address + size <= base + length:
                data = self.at(place + address - base, size)
                return data if len(data) == size else None
        return None

    def get(self, address, form):
        data = self.bytes(address, struct.calcsize(form))
        return None if data is None else struct.unpack(form, data)

    def word(self, address):
        return (self.get(address, "<I") or (0,))[0]

    def pointer(self, name):
        return self.symbols[name]

    def list(self, address):
        """(count, address) of a list, (0, 0) for none."""
        n, a = self.get(address, "<iI") or (0, 0)
        return (n, a) if 0 < n < 100000 else (0, 0)

    def structure(self, index):
        """Has structure INDEX read at its own address, as the game does when it switches to it."""
        n, a = self.list(self.scenario + STRUCTURES)
        if not 0 <= index < n:
            raise SystemExit("the level has %d structures" % n)
        place, size, address = self.get(a + index * STRUCTURE_SIZE, "<3I")
        self.parts = self.parts[:2] + [(address, size, place)]
        structure = self.word(address + 4)
        self.symbols = {"g_loaded_level_section": structure, "g_structure_collision_bsp": self.word(structure + 0x18)}

    def boxes(self):
        """The trigger volumes as drive.py's watches read them."""
        n, a = self.list(self.scenario + VOLUMES)
        return n, dict((drive.box_spec(i, f), self.bytes(a + VOLUME_SIZE * i + f, 12))
                       for i in range(n) for f in drive.BOX_FIELDS)

    def carrier(self, index):
        """The script object number of what trigger volume INDEX hangs on (its box is then a place of that object's own
        frame), or -1 for one of the level's own."""
        n, a = self.list(self.scenario + VOLUMES)
        return self.get(a + VOLUME_SIZE * index + 4, "<h")[0] if 0 <= index < n else -1

    def machine(self, index):
        """(type, script object number, place, turn about the upright, flags) of a placed machine. Flag 1: a door that
        does not open by itself for a unit (src/machine_object_type.cpp, machine_place); without a number no script
        can open it either."""
        a = self.list(self.scenario + MACHINES)[1] + index * MACHINE_SIZE
        kind, name = self.get(a, "<hh")
        return kind, name, self.get(a + 8, "<3f"), self.get(a + 0x14, "<f")[0], self.word(a + 0x3c)

    def weapons(self):
        """[(type, script object number, place)] of the weapons the level keeps."""
        n, a = self.list(self.scenario + WEAPONS)
        return [self.get(a + i * WEAPON_SIZE, "<hh") + (self.get(a + i * WEAPON_SIZE + 8, "<3f"),) for i in range(n)]

    def tag_of(self, address, group, span):
        """The address of the first tag of GROUP that the SPAN bytes at ADDRESS refer to, or 0."""
        want, raw = struct.unpack(">I", group)[0], self.bytes(address, span) or b""
        for o in range(0, len(raw) - 7, 4):
            got, index = struct.unpack_from("<2I", raw, o)
            entry = self.instances + (index & 0xffff) * INSTANCE
            if got == want and index != 0xffffffff and self.word(entry) == want:
                return self.word(entry + 8)
        return 0

    def type_tag(self, kind):
        index = self.word(self.list(self.scenario + TYPES)[1] + kind * TYPE_SIZE + 4)
        return self.word(self.instances + (index & 0xffff) * INSTANCE + 8)

    def shape(self, index):
        """A placed machine's own collision surfaces in the world, [(corners, the way up)]: every part where the
        model's nodes first are (an animation may move it)."""
        kind, _, place, yaw, _ = self.machine(index)
        model = self.tag_of(self.type_tag(kind), b"hlmt", 0xc0)
        shape = self.tag_of(model, b"coll", 0x100) if model else 0
        if not shape:
            return []
        n, a = self.list(model + NODES)
        nodes = [self.get(a + k * NODE_SIZE, "<4x4h3f4f") for k in range(n)]
        cos, sin = math.cos(yaw), math.sin(yaw)

        def out(node, v, moved=1.0):
            while 0 <= node < len(nodes):       # (a node's parent comes before it in the list)
                row = nodes[node]
                v = [a + moved * b for a, b in zip(turned(row[7:11], v), row[4:7])]
                node = row[0] if row[0] < node else -1
            return [moved * place[0] + cos * v[0] - sin * v[1], moved * place[1] + sin * v[0] + cos * v[1],
                    moved * place[2] + v[2]]
        got = []
        regions, a = self.list(shape + 0x1c)
        for r in range(regions):
            looks, b = self.list(a + r * 0xc + 4)
            meshes, c = self.list(b + 4) if looks else (0, 0)       # (the first look only)
            for k in range(meshes):
                node = self.get(c + k * 0x44, "<h")[0]
                for corners, normal in menu_fight.Mesh.polygons(self, c + k * 0x44 + 4):
                    got.append(([out(node, p) for p in corners], out(node, normal, 0.0)))
        return got


def turned(q, v):
    """v turned by the quaternion q (x, y, z, w), of any length."""
    x, y, z, w = q
    n = (x * x + y * y + z * z + w * w) or 1.0
    t = [2.0 * (y * v[2] - z * v[1]) / n, 2.0 * (z * v[0] - x * v[2]) / n, 2.0 * (x * v[1] - y * v[0]) / n]
    return [v[0] + w * t[0] + y * t[2] - z * t[1], v[1] + w * t[1] + z * t[0] - x * t[2],
            v[2] + w * t[2] + x * t[1] - y * t[0]]


class Part(menu_fight.Mesh):
    """The grid of the surfaces that touch a region of the start's frame, with more surfaces added. The region may be a
    function: it is given what the structure's own surfaces take up (x0, x1, y0, y1, z0, z1)."""

    def __init__(self, memory, frame, region, more=()):
        self.frame, self.region, self.more = frame, region, list(more)
        menu_fight.Mesh.__init__(self, memory)

    def share(self, lots):
        if callable(self.region):
            ends = [[], [], []]
            for polygons, matrix in lots:
                for corners, _ in polygons:
                    for c in corners:
                        if matrix is not None:
                            c = [matrix[10 + k] + matrix[0] * sum(matrix[1 + 3 * j + k] * c[j] for j in range(3)) for k in range(3)]
                        for k, v in enumerate(self.frame.into(c)):
                            ends[k].append(v)
            self.region = self.region(tuple(f(e) for e in ends for f in (min, max)) if ends[0] else None)
        x0, x1, y0, y1, z0, z1 = self.region
        keep = []
        for polygons, matrix in lots + [(self.more, None)]:
            for corners, normal in polygons:
                if matrix is not None:
                    scale, f, l, u, p = matrix[0], matrix[1:4], matrix[4:7], matrix[7:10], matrix[10:13]
                    corners = [[p[k] + scale * (f[k] * c[0] + l[k] * c[1] + u[k] * c[2]) for k in range(3)]
                               for c in corners]
                    normal = [f[k] * normal[0] + l[k] * normal[1] + u[k] * normal[2] for k in range(3)]
                at = list(zip(*[self.frame.into(c) for c in corners]))
                sides = ((x0, x1), (y0, y1), (z0, z1))
                if all(min(at[k]) < hi and max(at[k]) > lo for k, (lo, hi) in enumerate(sides)):
                    corners = self.cropped(corners)
                    if len(corners) > 2:
                        keep.append((corners, normal))
        self.kept = len(keep)
        # (the reader puts all that is lower than its lowest layer into that one: a deep level is laid out higher up)
        lift = 0.0
        if keep:
            lowest = max(min(c[2] for corners, _ in keep for c in corners), self.frame.world((0.0, 0.0, z0))[2])
            lift = max(0.0, menu_fight.LAYER * math.ceil((self.low + 1.0 - lowest) / menu_fight.LAYER))
        menu_fight.Mesh.share(self, [([([(c[0], c[1], c[2] + lift) for c in corners], normal) for corners, normal in keep]
                                      if lift else keep, None)])
        if lift:
            self.floors = dict((key, [h - lift for h in heights]) for key, heights in self.floors.items())
            self.low -= lift

    def cropped(self, corners):
        """A surface's part inside the region's four sides (some are hundreds of units long)."""
        for k in (0, 1):
            for limit, sign in ((self.region[2 * k], -1.0), (self.region[2 * k + 1], 1.0)):
                over = [sign * (self.frame.into(c)[k] - limit) for c in corners]
                out = []
                for i, (c, o) in enumerate(zip(corners, over)):
                    b, was = corners[i - 1], over[i - 1]
                    if (was > 0.0) != (o > 0.0):
                        t = was / (was - o)
                        out.append([b[j] + t * (c[j] - b[j]) for j in range(3)])
                    if o <= 0.0:
                        out.append(c)
                corners = out
                if len(corners) < 3:
                    return []
        return corners

    def body(self, x, y, z):
        bits, solid = self.layers(z + CLEAR, z + menu_fight.HEAD), self.solid
        return bool((solid.get((x, y), 0) | solid.get((x + 1, y), 0) | solid.get((x - 1, y), 0) |
                     solid.get((x, y + 1), 0) | solid.get((x, y - 1), 0)) & bits)


class Frame:
    """The start's frame: its place in the world and its facing."""

    def __init__(self, origin, facing):
        self.origin, self.cos, self.sin = origin, math.cos(facing), math.sin(facing)

    def into(self, p):
        x, y = p[0] - self.origin[0], p[1] - self.origin[1]
        return x * self.cos + y * self.sin, y * self.cos - x * self.sin, p[2] - self.origin[2]

    def world(self, q):
        return (self.origin[0] + q[0] * self.cos - q[1] * self.sin, self.origin[1] + q[0] * self.sin + q[1] * self.cos,
                self.origin[2] + q[2])


def plan(ways, frame, start, goal):
    """[(place in the start's frame, how it is reached: "walk", "drop" or "jump")] with the places a straight walk
    does not need left out, or None where there is no floor or no way."""
    a, b = ways.place(frame.world(start)), ways.place(frame.world(goal))
    found = ways.way(a, b, 400000) if a and b else None
    if not found:
        return None
    out, i = [(found[0][0], "walk")], 0
    while i < len(found) - 1:
        j = i + 1
        if found[j][1] == "walk":
            for k in range(j + 1, min(len(found), i + 60)):
                if found[k][1] != "walk":
                    break
                if ways.straight(found[i][0], found[k][0]):
                    j = k
        out.append(found[j])
        i = j
    return [(frame.into(ways.point(p)), how) for p, how in out]


def level(folder, volumes):
    """The map file with that many trigger volumes (the first by name order), and what drive.py reads of them."""
    for path in sorted(glob.glob(os.path.join(folder, "maps", "*"))):
        try:
            got = MapFile(path)
            n, reads = got.boxes()
        except (OSError, struct.error, TypeError):
            continue
        if n == volumes:
            return got, reads
        got.close()
    raise SystemExit("no map there has %d trigger volumes" % volumes)


def numbers(text, count=None):
    got = tuple(float(x) for x in text.split(","))
    if count and len(got) != count:
        raise argparse.ArgumentTypeError("%d numbers wanted: %s" % (count, text))
    return got


def shown(q):
    return "(%.2f, %.2f, %.2f)" % tuple(q)


def main(argv):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--data", default=os.environ.get("HALO2_PORT_DRIVE_D"), help="the folder that holds maps/")
    ap.add_argument("--volumes", type=int, default=52, help="the level: how many trigger volumes it has")
    ap.add_argument("--structure", type=int, default=0)
    ap.add_argument("--region", type=lambda t: numbers(t, 6), help="x0,x1,y0,y1,z0,z1 in the start's frame")
    ap.add_argument("--machines", default="", help="the placed machines whose shapes to add, by number")
    ap.add_argument("--frame", type=lambda t: numbers(t, 4), help="the start in the world: x,y,z,degrees (the third "
                    "level's is taken from its boxes, the fourth's and the fifth's is drive.py's)")
    ap.add_argument("--jump", type=float, default=1.2, help="how high a jump reaches (1.08; 1.3 crouched)")
    ap.add_argument("--drop", type=float, default=4.0)
    ap.add_argument("--list", action="store_true")
    ap.add_argument("--weapons", action="store_true")
    ap.add_argument("--boxes", default="")
    ap.add_argument("places", nargs="*", type=lambda t: numbers(t, 3))
    a = ap.parse_args(argv)
    if not a.data:
        ap.error("--data, or HALO2_PORT_DRIVE_D")
    memory, reads = level(a.data, a.volumes)
    if a.frame:
        frame = Frame(a.frame[:3], math.radians(a.frame[3]))
    else:
        got = (drive.START4, 0.0) if a.volumes in (drive.VOLUMES4, drive.VOLUMES5) else drive.start_frame(reads)
        if got is None:
            ap.error("--frame is needed for this level")
        frame = Frame(*got)
    for n in [int(x) for x in a.boxes.split(",") if x]:
        b = drive.box(reads, n)
        if b is None:
            print("volume %d: not a box" % n)
            continue
        on = memory.carrier(n)
        ends = [[b[3][k] + b[0][k] * b[4][0] * i + b[1][k] * b[4][1] * j for k in range(3)]
                for i, j in ((0, 0), (1, 0), (1, 1), (0, 1))]
        print("volume %d: %s, %.2f high%s" % (n, " ".join(shown(q if on >= 0 else frame.into(q)) for q in ends), b[4][2],
                                              ", in the frame of script object %d, on which it hangs" % on if on >= 0 else ""))
    region = a.region or (-1e6, 1e6) * 3
    if a.list:
        for i in range(memory.list(memory.scenario + MACHINES)[0]):
            kind, name, place, _, flags = memory.machine(i)
            q = frame.into(place)
            if all(region[2 * k] <= q[k] <= region[2 * k + 1] for k in range(3)):
                size = memory.get(memory.type_tag(kind) + 4, "<f")
                print("machine %d: type %d, script object %d, at %s, %.1f across%s" % (
                    i, kind, name, shown(q), 2.0 * size[0] if size else 0.0,
                    ", not by itself" if flags & 1 else ""))
    for i, (kind, name, place) in enumerate(memory.weapons() if a.weapons else ()):
        q = frame.into(place)
        if all(region[2 * k] <= q[k] <= region[2 * k + 1] for k in range(3)):
            print("weapon %d: type %d, script object %d, at %s" % (i, kind, name, shown(q)))
    if len(a.places) < 2:
        return 0
    memory.structure(a.structure)
    menu_fight.STEP, menu_fight.JUMP, menu_fight.DROP = STEP, a.jump, a.drop
    more = [s for i in a.machines.split(",") if i for s in memory.shape(int(i))]
    mesh = Part(memory, frame, region, more)
    print("%d of the structure's %d surfaces and the machines' %d kept, %d places to stand at" % (
        mesh.kept, mesh.surfaces, len(more), sum(len(v) for v in mesh.floors.values())))
    ways, bad = menu_fight.Ways(mesh), 0
    for start, goal in zip(a.places, a.places[1:]):
        way = plan(ways, frame, start, goal)
        bad += way is None
        print("%s to %s: %s" % (shown(start), shown(goal), "no way" if way is None else ", ".join(
            shown(q) + ("" if how in (None, "walk") else " " + how) for q, how in way)))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
