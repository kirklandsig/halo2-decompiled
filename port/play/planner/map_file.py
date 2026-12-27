"""A level's map file, read in place as the game lays it out in memory: trigger volumes, placed machines and
weapons, and collision meshes."""
import glob
import math
import os
import struct

import menu_fight
from driver.watches import BOX_FIELDS, VOLUME_SIZE, box_spec

# the map file's header (include/map_tags_and_load_progress.h, s_cache_header): where the tags are in the file, the size
# of their two parts, and the size of the memory they are read into, the second part at its end
TAG_PLACE = 0x10
TAGS_HEADER = 0x20      # the tags' own header; its first word points just past it
INSTANCE = 16           # a tag's entry: its group, its number, its address, its size
# the scenario's lists (count, address): the machines, their types, the trigger volumes, the structures
# (src/scenario_structure_change.cpp), and the sizes of an entry of each
MACHINES, MACHINE_SIZE, TYPES, TYPE_SIZE = 0xa8, 0x48, 0xb0, 0x28
WEAPONS, WEAPON_SIZE = 0x90, 0x54       # (a placed one begins as a machine does: type, script object, flags, place)
VOLUMES = 0x108
STRUCTURES, STRUCTURE_SIZE = 0x210, 0x44
# a model's nodes: each one's parent, place and turn at rest (src/object_transforms.cpp reads the parents there)
NODES, NODE_SIZE = 0x78, 0x5c


class MapFile:
    """Read map data by the addresses the game uses in memory.
    at reads a file offset. bytes translates a game address to a file offset using the two tag sections
    and the current structure. Calling structure replaces the previous structure's mapping."""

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
            raise ValueError("the level has %d structures, and no number %d" % (n, index))
        place, size, address = self.get(a + index * STRUCTURE_SIZE, "<3I")
        self.parts = self.parts[:2] + [(address, size, place)]
        structure = self.word(address + 4)
        self.symbols = {"g_loaded_level_section": structure, "g_structure_collision_bsp": self.word(structure + 0x18)}

    def boxes(self):
        """The trigger volumes as drive.py's watches read them."""
        n, a = self.list(self.scenario + VOLUMES)
        return n, dict((box_spec(i, f), self.bytes(a + VOLUME_SIZE * i + f, 12))
                       for i in range(n) for f in BOX_FIELDS)

    def carrier(self, index):
        """The script object number of what trigger volume INDEX hangs on (its box is then a place of that object's own
        frame), or -1 for one of the level's own."""
        n, a = self.list(self.scenario + VOLUMES)
        return self.get(a + VOLUME_SIZE * index + 4, "<h")[0] if 0 <= index < n else -1

    def machines(self):
        """The placed machines, each as machine() has it."""
        count, _ = self.list(self.scenario + MACHINES)
        return [self.machine(i) for i in range(count)]

    def machine_at(self, index):
        """Where a placed machine's entry begins."""
        _, first = self.list(self.scenario + MACHINES)
        return first + index * MACHINE_SIZE

    def machine(self, index):
        """(type, script object number, place, turn about the upright, flags) of a placed machine. Flag 1: a door
        that does not open by itself for a unit (src/machine_object_type.cpp, machine_place); without a number no
        script can open it either."""
        at = self.machine_at(index)
        kind, name = self.get(at, "<hh")
        return kind, name, self.get(at + 8, "<3f"), self.get(at + 0x14, "<f")[0], self.word(at + 0x3c)

    def looks_shut(self, index):
        """Whether a placed machine looks shut for good: not automatic, no script object number, no device
        group, and not placed open. A melee hit may still open it."""
        at, (_, name, _, _, flags) = self.machine_at(index), self.machine(index)
        return bool(flags & 1) and name < 0 and not self.word(at + 0x38) & 1 and self.get(at + 0x34, "<hh") == (-1, -1)

    def stands_in(self, at):
        """A bit for each structure the planner puts a placed object without a number in:
        its mask, where its policy is 2, else the one it was made for, or all."""
        mask, origin, policy = self.get(at + 0x26, "<H")[0], self.get(at + 0x2c, "<h")[0], self.get(at + 0x30, "<b")[0]
        return mask if policy == 2 else 0xffff if origin == -1 else 1 << origin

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
        _, first = self.list(self.scenario + TYPES)
        index = self.word(first + kind * TYPE_SIZE + 4)
        return self.word(self.instances + (index & 0xffff) * INSTANCE + 8)

    def shape(self, index):
        """Return the machine's collision surfaces as (corners, outward face normal) pairs in world coordinates.
        Use the first variant of each region with the model's nodes at rest. Animation may move them."""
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
                parent, _, _, _, x, y, z, *turn = nodes[node]
                v = [a + moved * b for a, b in zip(turned(turn, v), (x, y, z))]
                node = parent if parent < node else -1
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


def level_file(folder, volumes):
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
