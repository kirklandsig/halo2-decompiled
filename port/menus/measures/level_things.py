"""What a level has in it: vehicles, weapons and equipment, and what a player carries."""
import struct

from measures.layout import HEADER_SIZE, OBJECTS, UNIT_GRENADES, UNIT_LIFE, UNIT_WEAPONS
from runner.memory import read_block, read_word
from runner.screens import POOL_DATA, POOL_MAXIMUM

OBJECTS_MOST = 0x1000      # largest object pool accepted by the census
# Each object header holds its kind at byte 3 and ends with the four-byte object address.
OBJECT_HEADER = struct.Struct("<3xB4xI")
OBJECT_ADDRESS_AT = OBJECT_HEADER.size - 4
WEAPON_SLOTS = struct.Struct("<4i")
VEHICLE = 1
KINDS = {VEHICLE: "vehicles", 2: "weapons", 3: "equipment"}   # the objects a variant's settings choose


def header_offset(index):
    """Return the offset of an occupied slot's header using the low 16 bits of the object index."""
    return (index & 0xffff) * HEADER_SIZE


def object_address(mem, objects, index):
    """Read the object address from the live header table, or return None for an empty index or failed read."""
    if not objects or index == -1:
        return None
    return read_word(mem, objects + header_offset(index) + OBJECT_ADDRESS_AT)


def weapon_indices(raw):
    """Return the unit's weapon indices in slot order, skipping empty slots."""
    if not raw:
        return []
    return [w for w in WEAPON_SLOTS.unpack_from(raw, UNIT_WEAPONS) if w != -1]


def level_census(probe):
    """Count vehicles, weapons and equipment by tag number, or return None if the object pool is unreadable.
    The result has a sorted list of [tag number, count] under each name in KINDS. When the measured player's unit can be
    read, it also has "life" (body and shield), "carried" (the weapons' tag numbers) and "grenades" (two counts)."""
    pool = read_word(probe.mem, probe.at(OBJECTS))
    if not pool:
        return None
    count = read_word(probe.mem, pool + POOL_MAXIMUM)
    data = read_word(probe.mem, pool + POOL_DATA)
    raw = read_block(probe.mem, data, count * HEADER_SIZE) if count and count <= OBJECTS_MOST else None
    if raw is None:
        return None
    tags, kinds = {}, {name: {} for name in KINDS.values()}
    for i, (kind, at) in enumerate(OBJECT_HEADER.iter_unpack(raw)):
        if at and kind in KINDS:
            tag = read_word(probe.mem, at)
            if tag is None:
                return None
            number = tag & 0xffff
            tags[i] = number
            counts = kinds[KINDS[kind]]
            counts[number] = counts.get(number, 0) + 1
    out = {name: sorted([number, count] for number, count in counts.items()) for name, counts in kinds.items()}
    unit = (probe.control() or (-1,))[0]
    if unit == -1:
        return out
    # Use the same snapshot as the counts above. A live read could see a different unit in this slot.
    _, at = OBJECT_HEADER.unpack_from(raw, header_offset(unit))
    held = read_block(probe.mem, at, UNIT_GRENADES + 2)
    if held:
        out["life"] = [round(x, 2) for x in struct.unpack_from("<ff", held, UNIT_LIFE)]
        out["carried"] = [tags.get(w & 0xffff) for w in weapon_indices(held)]
        out["grenades"] = list(held[UNIT_GRENADES:UNIT_GRENADES + 2])
    return out
