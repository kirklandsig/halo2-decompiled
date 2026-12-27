"""What a level has in it: vehicles, weapons and equipment, and what a player carries."""
import struct

from measures.layout import HEADER_SIZE, OBJECTS, POOL_MAXIMUM, UNIT_GRENADES, UNIT_LIFE, UNIT_WEAPONS
from runner.memory import read_block, read_word
from runner.screens import POOL_DATA

OBJECTS_MOST = 0x1000      # largest object pool accepted by the census
WEAPON_SLOTS = struct.Struct("<4i")
VEHICLE = 1
KINDS = {VEHICLE: "vehicles", 2: "weapons", 3: "equipment"}   # the objects a variant's settings choose


def weapon_indices(raw):
    """Return the unit's weapon indices in slot order, skipping empty slots."""
    if not raw:
        return []
    return [w for w in WEAPON_SLOTS.unpack_from(raw, UNIT_WEAPONS) if w != -1]


def level_census(probe):
    """Count vehicles, weapons and equipment by tag number, or return None if the object pool is unreadable.
    Include the measured player's life, shield, weapons and grenades when available."""
    pool = read_word(probe.mem, probe.at(OBJECTS))
    count, data = ((read_word(probe.mem, pool + POOL_MAXIMUM), read_word(probe.mem, pool + POOL_DATA)) if pool
                   else (None, None))
    raw = read_block(probe.mem, data, count * HEADER_SIZE) if count and count <= OBJECTS_MOST else None
    if raw is None:
        return None
    tags, kinds = {}, dict((name, {}) for name in KINDS.values())
    for i in range(count):
        _, flags, kind, _, at = struct.unpack_from("<hBBII", raw, i * HEADER_SIZE)
        if at and kind in KINDS:
            tag = read_word(probe.mem, at)
            tags[i] = tag & 0xffff if tag is not None else None
            kinds[KINDS[kind]][tags[i]] = kinds[KINDS[kind]].get(tags[i], 0) + 1
    out = dict((name, sorted([k, n] for k, n in found.items())) for name, found in kinds.items())
    unit = (probe.control() or (-1,))[0]
    at = unit != -1 and struct.unpack_from("<I", raw, (unit & 0xffff) * HEADER_SIZE + 8)[0]
    held = read_block(probe.mem, at, UNIT_GRENADES + 2)
    if held:
        out["life"] = [round(x, 2) for x in struct.unpack_from("<ff", held, UNIT_LIFE)]
        out["carried"] = [tags.get(w & 0xffff) for w in weapon_indices(held)]
        out["grenades"] = list(held[UNIT_GRENADES:UNIT_GRENADES + 2])
    return out
