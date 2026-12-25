"""port/winplay/player/weapons.py: what a weapon's own record and its definition say: its kind, how it fires, what is left in
it, and whether a player may take it.

A weapon with a charge has no rounds and no magazine: the part used of its charge is kept in the weapon, and it counts here
as so many rounds when whole. Of a kind the unit holds the game gives none beside it: the one that lies there is changed for
the held one, and only when more of that one's charge is used (src/unit_object_type.cpp). A definition can name another that
counts as its kind, and one with a flag set is no player's, however many rounds it has."""

import math
import struct

from winplay.player.common import CUT_BLADE, OBJECT_PARENT

WEAPON_USED = 0x184             # the part used of a weapon's charge
CHARGE_ROUNDS = 80              # the rounds a whole charge counts as
# a definition's fields: its flags, its first trigger's count and address, its magazines, the kind it counts as
DEFINITION_FLAGS, BARRED = 0x12c, 1 << 29
DEFINITION_MAGAZINES, DEFINITION_TRIGGERS, DEFINITION_LIKE = 0x2c0, 0x2c8, 0x304
TRIGGER_BEHAVIOR = 6            # what a trigger does while it is held
# An item in a unit's keeping that is not in its hand has no holder either: the game hides it at the unit's place and marks it
# by a flag. One may also be taken from a machine and from a crate (src/player_interaction.cpp)
ITEM_FLAGS, ITEM_KEPT = 0x12c, 1
ITEM_HOLDERS = (7, 11)


def definition_field(watcher, kind, offset, form):
    """The values at OFFSET of the definition KIND, as struct's FORM has them; None where they cannot be read."""
    at = watcher.record("!", kind) if kind is not None and hasattr(watcher, "record") else None
    raw = watcher.read_at(at + offset, struct.calcsize(form)) if at else None
    return None if raw is None else struct.unpack(form, raw)


def weapon_kind(watcher, obj):
    """The kind of the weapon at OBJ: its definition's handle, or None."""
    raw = watcher.read_at(obj, 4) if hasattr(watcher, "record") else None
    return None if raw is None else struct.unpack("<i", raw)[0]


def weapon_kinds(watcher, obj):
    """The kinds the weapon at OBJ counts as: its own, and the one that names."""
    kind = weapon_kind(watcher, obj)
    like = definition_field(watcher, kind, DEFINITION_LIKE, "<i")
    return [k for k in (kind, like and like[0]) if k not in (None, -1)]


def weapon_charge(watcher, obj):
    """The charge left in the weapon at OBJ, counted as rounds; None for one with a magazine."""
    magazines = definition_field(watcher, weapon_kind(watcher, obj), DEFINITION_MAGAZINES, "<i")
    raw = watcher.read_at(obj + WEAPON_USED, 4) if magazines == (0,) else None
    used = -1.0 if raw is None else struct.unpack("<f", raw)[0]
    return int(round(CHARGE_ROUNDS * (1.0 - used))) if 0.0 <= used <= 1.0 else None


def weapon_trigger(watcher, obj):
    """What the first trigger of the weapon at OBJ does while it is held, or None."""
    count, first = definition_field(watcher, weapon_kind(watcher, obj), DEFINITION_TRIGGERS, "<iI") or (0, 0)
    raw = watcher.read_at(first + TRIGGER_BEHAVIOR, 2) if count > 0 and first else None
    return None if raw is None else struct.unpack("<h", raw)[0]


def weapon_barred(watcher, obj):
    """Whether no player may take the weapon at OBJ."""
    flags = definition_field(watcher, weapon_kind(watcher, obj), DEFINITION_FLAGS, "<I")
    return flags is not None and bool(flags[0] & BARRED)


def lies_free(watcher, obj):
    """Whether the item at OBJ lies about, for the unit to take."""
    parent, flags = watcher.read_at(obj + OBJECT_PARENT, 4), watcher.read_at(obj + ITEM_FLAGS, 4)
    if parent is None or flags is None or struct.unpack("<I", flags)[0] & ITEM_KEPT:
        return False
    parent = struct.unpack("<i", parent)[0]
    return parent == -1 or watcher.object_type(parent) in ITEM_HOLDERS


def blade_kinds(lying, places):
    """The kinds of the weapons LYING [(kind, index, place)] that a "blade" line's PLACES mean: those that lie at two of them
    at least, or at the one there is. What an enemy dropped beside a place is of another kind, and lies at one."""
    at = {}
    for kind, _, q in lying:
        at.setdefault(kind, set()).update(n for n, p in enumerate(places) if math.dist(q, p) <= CUT_BLADE)
    return {kind for kind, got in at.items() if got and len(got) >= min(2, len(places))}
