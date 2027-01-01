"""A level's map file, read in place as the game lays it out in memory: trigger volumes, placed machines and
weapons, and collision meshes."""
import math
import struct

import game_copy
import menu_fight
from driver.watches import BOX_FIELDS, VOLUME_SIZE, box_spec

# A tag is a data record such as a model or a collision shape. The map file's header
# (include/maps/map_tags_and_load_progress.h, s_cache_header) gives the location of the tags, the size
# of their two parts, and the size of the memory they are read into, the second part at its end
TAG_PLACE = 0x10
TAGS_HEADER = 0x20      # the tags' own header; its first word points just past it
INSTANCE = 16           # a tag's entry: its group, its number, its address, its size
INSTANCE_ADDRESS = 8
LIST_COUNT_LIMIT = 100000      # reject counts at or above this value
# the scenario's lists (count, address): the machines, their types, the trigger volumes, the structures
# (src/maps/scenario_structure_change.cpp), and the sizes of an entry of each
MACHINES, MACHINE_SIZE, TYPES, TYPE_SIZE = 0xa8, 0x48, 0xb0, 0x28
TYPE_TAG_INDEX = 4
WEAPONS, WEAPON_SIZE = 0x90, 0x54       # (a placed one begins as a machine does: type, script object, flags, place)
VOLUMES, VOLUME_CARRIER = 0x108, 4
BOX_FIELD_SIZE = struct.calcsize("<3f")
STRUCTURES, STRUCTURE_SIZE = 0x210, 0x44
LOADED_SECTION_POINTER, COLLISION_MESH_POINTER = 4, 0x18
# Placement fields shared by machines and weapons (include/maps/scenario_object_placement.h).
OBJECT_POSITION, OBJECT_YAW = 0x08, 0x14
STRUCTURE_MASK, ORIGIN_STRUCTURE, STRUCTURE_POLICY = 0x26, 0x2c, 0x30
USE_STRUCTURE_MASK, ALL_STRUCTURES = 2, 0xffff
# A machine adds power and position groups, device flags and its own flags (src/objects/devices.cpp,
# src/objects/machine_object_type.cpp). The two flag words use the same bit for different purposes.
DEVICE_GROUPS, DEVICE_FLAGS, MACHINE_FLAGS = 0x34, 0x38, 0x3c
DEVICE_INITIALLY_OPEN, MACHINE_NOT_AUTOMATIC = 1, 1
# a model's nodes: each one's parent, place and turn at rest (src/objects/object_transforms.cpp reads the parents there)
NODES, NODE_SIZE = 0x78, 0x5c
# Bytes to search for the machine's model reference and the model's collision reference.
MACHINE_MODEL_SPAN, MODEL_COLLISION_SPAN = 0xc0, 0x100
COLLISION_REGIONS, REGION_SIZE, MESH_SIZE = 0x1c, 0xc, 0x44
REGION_VARIANTS, VARIANT_MESHES, MESH_POLYGONS = 4, 4, 4


class MapFile:
    """Read map data by the addresses the game uses in memory.
    at reads at an offset from the map's start, which in a disc image is not the start of the file, and stops
    at the map's end. bytes translates a game address to such an offset using the two tag sections
    and the current structure. Calling structure replaces the previous structure's mapping.
    menu_fight.Mesh takes a MapFile in place of a running game's memory (menu_fight.Memory). It uses bytes, get,
    word and pointer. pointer gives the two addresses that structure puts into symbols."""

    def instance_entry(self, index):
        """Locate the tag's table entry by the low 16 bits of its index."""
        return self.instances + (index & 0xffff) * INSTANCE

    def __init__(self, map_place):
        """Open the map at this place of the player's copy of the game (game_copy.Place)."""
        self.file, self.start, self.size = open(map_place.path, "rb", buffering=0), map_place.start, map_place.size
        place, first, second, whole = struct.unpack("<4I", self.at(TAG_PLACE, 16))
        self.base = struct.unpack("<I", self.at(place, 4))[0] - TAGS_HEADER
        self.parts = [(self.base, first, place), (self.base + whole - second, second, place + first)]
        _, _, self.instances, scenario = struct.unpack("<IiIi", self.bytes(self.base, 16))
        self.scenario = self.word(self.instance_entry(scenario) + INSTANCE_ADDRESS)
        self.symbols = {}

    def close(self):
        self.file.close()

    def at(self, place, size):
        self.file.seek(self.start + place)
        return self.file.read(max(0, min(size, self.size - place)))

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
        return (n, a) if 0 < n < LIST_COUNT_LIMIT else (0, 0)

    def structure(self, index):
        """Has structure INDEX read at its own address, as the game does when it switches to it."""
        n, a = self.list(self.scenario + STRUCTURES)
        if not 0 <= index < n:
            raise ValueError("the level has %d structures, and no number %d" % (n, index))
        place, size, address = self.get(a + index * STRUCTURE_SIZE, "<3I")
        self.parts = self.parts[:2] + [(address, size, place)]
        structure = self.word(address + LOADED_SECTION_POINTER)
        collision = self.word(structure + COLLISION_MESH_POINTER)
        self.symbols = {"g_loaded_level_section": structure, "g_structure_collision_bsp": collision}

    def boxes(self):
        """Return (the number of trigger volumes, {watch: bytes}) with the box fields of every volume.
        The keys are those of box_spec in driver/watches.py, so geometry.box can take the dictionary as reads."""
        n, a = self.list(self.scenario + VOLUMES)
        return n, dict((box_spec(i, f), self.bytes(a + VOLUME_SIZE * i + f, BOX_FIELD_SIZE))
                       for i in range(n) for f in BOX_FIELDS)

    def carrier(self, index):
        """The script object number of what trigger volume INDEX hangs on, or -1 for one of the level's own.
        An attached box is relative to the named node of that object."""
        n, a = self.list(self.scenario + VOLUMES)
        return self.get(a + VOLUME_SIZE * index + VOLUME_CARRIER, "<h")[0] if 0 <= index < n else -1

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
        that does not open by itself for a unit (machine_object_type.cpp, machine_place).
        A script can still open an unnamed door through its position group."""
        at = self.machine_at(index)
        kind, name = self.get(at, "<hh")
        position = self.get(at + OBJECT_POSITION, "<3f")
        yaw = self.get(at + OBJECT_YAW, "<f")[0]
        return kind, name, position, yaw, self.word(at + MACHINE_FLAGS)

    def looks_shut(self, index):
        """Whether a placed machine looks shut for good: not automatic, no script object number, no device
        group, and not placed open. A melee hit may still open it."""
        at, (_, name, _, _, flags) = self.machine_at(index), self.machine(index)
        return (bool(flags & MACHINE_NOT_AUTOMATIC) and name < 0
                and not self.word(at + DEVICE_FLAGS) & DEVICE_INITIALLY_OPEN
                and self.get(at + DEVICE_GROUPS, "<hh") == (-1, -1))

    def stands_in(self, at):
        """A bit for each structure the planner puts a placed object without a number in:
        its mask, where its policy is 2, else the one it was made for, or all."""
        mask = self.get(at + STRUCTURE_MASK, "<H")[0]
        origin = self.get(at + ORIGIN_STRUCTURE, "<h")[0]
        policy = self.get(at + STRUCTURE_POLICY, "<b")[0]
        if policy == USE_STRUCTURE_MASK:
            return mask
        return ALL_STRUCTURES if origin == -1 else 1 << origin

    def weapons(self):
        """[(type, script object number, place)] of the weapons the level keeps."""
        n, a = self.list(self.scenario + WEAPONS)
        entries = (a + i * WEAPON_SIZE for i in range(n))
        return [self.get(at, "<hh") + (self.get(at + OBJECT_POSITION, "<3f"),) for at in entries]

    def tag_of(self, address, group, span):
        """The address of the first tag of GROUP that the SPAN bytes at ADDRESS refer to, or 0."""
        want, raw = struct.unpack(">I", group)[0], self.bytes(address, span) or b""
        for o in range(0, len(raw) - 7, 4):
            got, index = struct.unpack_from("<2I", raw, o)
            if got != want or index == 0xffffffff:
                continue
            entry = self.instance_entry(index)
            if self.word(entry) == want:
                return self.word(entry + INSTANCE_ADDRESS)
        return 0

    def type_tag(self, kind):
        """Return the tag address for an entry in the scenario's list of machine types."""
        _, first = self.list(self.scenario + TYPES)
        index = self.word(first + kind * TYPE_SIZE + TYPE_TAG_INDEX)
        return self.word(self.instance_entry(index) + INSTANCE_ADDRESS)

    def shape(self, index):
        """Return the machine's collision surfaces as (corners, outward face normal) pairs in world coordinates.
        Use the first variant of each region with the model's nodes at rest. Animation may move them.
        Apply only the placement's position and yaw. Ignore its pitch, roll and scale."""
        kind, _, place, yaw, _ = self.machine(index)
        model = self.tag_of(self.type_tag(kind), b"hlmt", MACHINE_MODEL_SPAN)
        shape = self.tag_of(model, b"coll", MODEL_COLLISION_SPAN) if model else 0
        if not shape:
            return []
        n, a = self.list(model + NODES)
        nodes = [self.get(a + k * NODE_SIZE, "<4x4h3f4f") for k in range(n)]
        cos, sin = math.cos(yaw), math.sin(yaw)

        def to_world(node, v, translate=True):
            """Rotate through the node's parents and the machine, translating points only."""
            while 0 <= node < len(nodes):       # Follow only parents earlier in the list.
                parent, _, _, _, x, y, z, *turn = nodes[node]
                v = [a + translate * b for a, b in zip(turned(turn, v), (x, y, z))]
                node = parent if parent < node else -1
            return [translate * place[0] + cos * v[0] - sin * v[1], translate * place[1] + sin * v[0] + cos * v[1],
                    translate * place[2] + v[2]]

        got = []
        regions, first_region = self.list(shape + COLLISION_REGIONS)
        for r in range(regions):
            variants, first_variant = self.list(first_region + r * REGION_SIZE + REGION_VARIANTS)
            if not variants:
                continue
            meshes, first_mesh = self.list(first_variant + VARIANT_MESHES)
            for k in range(meshes):
                mesh = first_mesh + k * MESH_SIZE
                node = self.get(mesh, "<h")[0]
                for corners, normal in menu_fight.Mesh.polygons(self, mesh + MESH_POLYGONS):
                    got.append(([to_world(node, p) for p in corners], to_world(node, normal, translate=False)))
        return got


def turned(q, v):
    """v turned by the quaternion q (x, y, z, w). A zero quaternion leaves v unchanged."""
    x, y, z, w = q
    n = (x * x + y * y + z * z + w * w) or 1.0
    t = [2.0 * (y * v[2] - z * v[1]) / n, 2.0 * (z * v[0] - x * v[2]) / n, 2.0 * (x * v[1] - y * v[0]) / n]
    return [v[0] + w * t[0] + y * t[2] - z * t[1], v[1] + w * t[1] + z * t[0] - x * t[2],
            v[2] + w * t[2] + x * t[1] - y * t[0]]


def level_file(copy, volumes):
    """Return the first map in name order with the requested number of trigger volumes.
    The result is a pair of the open MapFile and a dictionary of box fields that geometry.box
    can read. Raise SystemExit if no map in the player's copy matches."""
    for _, place in sorted(item for item in game_copy.files_one_folder_deep(copy).items() if item[0].lower().startswith("maps/")):
        try:
            got = MapFile(place)
            n, reads = got.boxes()
        except (OSError, struct.error, TypeError):
            continue
        if n == volumes:
            return got, reads
        got.close()
    raise SystemExit("no map there has %d trigger volumes" % volumes)
