"""port/winplay/carriers.py: find the world coordinates of a trigger volume attached to a moving object.

The volume identifies the object by its index in the level's list of named objects and a model node by name.
The box's position, forward and up are relative to that node. Its matrix holds the scale, forward, left, up
and position, in that order."""

import struct

from winplay.geometry import from_node, rotate_from_node
from winplay.image import IMAGE_BASE
from winplay.memory import NAMED_MOST, NAMED_OBJECTS, TAG_DEFINITION, TAG_ENTRY_SIZE

VOLUMES, VOLUME_SIZE, VOLUME_NODE = 0x10c, 0x44, 8      # volume table offset, bytes per volume, node name offset
CARRIER_MODEL, CARRIER_MATRICES = 0x38, 0x116   # model field in the definition, matrix offset field in the object
NODE_MATRIX = struct.Struct("<13f")            # scale, three axes and position
CARRIER_MATRIX = NODE_MATRIX.size
NODE_COUNT, NODES, NODE_SIZE = 0x78, 0x7c, 0x5c     # a model: how many nodes it has, their table, the bytes of one
NODES_MOST = 256


class Reader:
    """Values of the process WATCHER reads, by address; None stands for a null address and for what cannot be read."""

    def __init__(self, watcher):
        self.watcher = watcher

    def value(self, address, form="<i"):
        """The number at ADDRESS."""
        raw = self.watcher.read_at(address, struct.calcsize(form)) if address else None
        return struct.unpack(form, raw)[0] if raw else None

    def pointer(self, address):
        return self.value(address, "<I") or None

    def definition(self, tags, handle):
        """The address of the definition of a handle, in the table TAGS."""
        return None if handle in (None, -1) else self.pointer(tags + TAG_ENTRY_SIZE * (handle & 0xffff) + TAG_DEFINITION)


def node_matrix(watcher, tags, obj, name):
    """The matrix of the node NAME of the object at OBJ, or None."""
    r = Reader(watcher)
    offset = r.value(obj + CARRIER_MATRICES, "<h") if obj else None
    data = r.definition(tags, r.value(obj, "<I")) if obj else None
    model = r.definition(tags, r.value(data + CARRIER_MODEL)) if data else None
    nodes = r.pointer(model + NODES) if model else None
    count = r.value(model + NODE_COUNT) if model else None
    if offset is None or not nodes or count is None or name is None:
        return None
    for k in range(min(count, NODES_MOST)):
        if r.value(nodes + NODE_SIZE * k) == name:
            raw = watcher.read_at(obj + offset + CARRIER_MATRIX * k, CARRIER_MATRIX)
            return NODE_MATRIX.unpack(raw) if raw else None
    return None


def carried_box(watcher, index, box):
    """Copy BOX for volume INDEX with its position, forward and up in world coordinates.
    "carried by" is the live object's index. "carrier" holds the object and tag table addresses and the node matrix.
    Return None if the object or the data needed to place the box is unavailable."""
    addresses, name_index = getattr(watcher, "addresses", None) or {}, box.get("volume object")
    globals_ = [addresses.get(n) for n in (NAMED_OBJECTS, "g_tag_instances", "g_scenario")]
    if name_index is None or name_index >= NAMED_MOST or None in globals_ or \
            any(box.get(r) is None for r in ("volume position", "volume forward", "volume up")):
        return None
    r = Reader(watcher)
    names, tags, scenario = (r.pointer(at + (watcher.base or 0) - IMAGE_BASE) for at in globals_)
    volumes = r.pointer(scenario + VOLUMES) if scenario else None
    handle = r.value(names + 4 * name_index) if names else None
    if not tags or not volumes or handle in (None, -1):
        return None
    obj = watcher.object_address(handle)
    m = node_matrix(watcher, tags, obj, r.value(volumes + VOLUME_SIZE * index + VOLUME_NODE))
    if m is None:
        return None

    # Only the position takes the node's scale and translation.
    return dict(box, **{"volume position": from_node(m, box["volume position"]),
                        "volume forward": rotate_from_node(m, box["volume forward"]),
                        "volume up": rotate_from_node(m, box["volume up"]),
                        "carried by": handle & 0xffff, "carrier": {"object": obj, "definitions": tags, "matrix": m}})
