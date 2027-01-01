"""port/winplay/player/weapons.py: what a weapon's own record and its definition say: its kind, how it fires, what is left in
it, and whether a player may take it.

For a weapon without a magazine, the part used of its charge is kept in the weapon, and a whole charge counts here
as so many rounds. Unless the unit can wield a pair, the game gives no second weapon of a kind it holds. One replaces
another of its kind only when it has more charge left (unit_object_type.cpp). A definition can name another that
counts as its kind, and one with a flag set is no player's, however many rounds it has."""

import math
import struct

from winplay.player.common import BLADE_MARK_RADIUS, OBJECT_MACHINE, OBJECT_PARENT

WEAPON_USED = 0x184             # the part used of a weapon's charge
CHARGE_ROUNDS = 80              # the rounds a whole charge counts as
# a definition's fields: its flags, with BARRED the one that keeps every player from taking the weapon; its magazines, its
# trigger count and first trigger's address, the kind it counts as
DEFINITION_FLAGS, BARRED = 0x12c, 1 << 29
DEFINITION_MAGAZINES, DEFINITION_TRIGGERS, DEFINITION_LIKE = 0x2c0, 0x2c8, 0x304
TRIGGER_BEHAVIOR = 6            # what a trigger does while it is held
# A stowed item has no parent but still belongs to the unit: the game hides it and keeps its carried flag set.
# One may also be taken from a machine and from a crate (src/players/player_interaction.cpp)
ITEM_FLAGS, ITEM_KEPT = 0x12c, 1
OBJECT_CRATE = 11
ITEM_HOLDERS = (OBJECT_MACHINE, OBJECT_CRATE)


def definition_field(watcher, kind, offset, form):
    """The values at OFFSET of the definition KIND, as struct's FORM has them; None where they cannot be read.
    "!" is the watch step that leads from a handle to its definition (WATCH_RECORDS in memory.py)."""
    at = watcher.record("!", kind)
    raw = watcher.read_at(at + offset, struct.calcsize(form)) if at else None
    return None if raw is None else struct.unpack(form, raw)


def weapon_kind(watcher, obj):
    """The kind of the weapon at OBJ: its definition's handle, or None."""
    raw = watcher.read_at(obj, 4)
    return None if raw is None else struct.unpack("<i", raw)[0]


def weapon_kinds(watcher, obj):
    """Return the weapon's own definition handle and the handle of any other kind its definition names.
    Omit missing or unreadable handles."""
    kind = weapon_kind(watcher, obj)
    like = definition_field(watcher, kind, DEFINITION_LIKE, "<i")
    return [k for k in (kind, like and like[0]) if k not in (None, -1)]


def weapon_charge(watcher, obj):
    """Return the charge left in the weapon at OBJ as a number of rounds.
    Return None if the weapon has a magazine, a required reading is unavailable or the fraction used is outside 0 to 1."""
    magazines = definition_field(watcher, weapon_kind(watcher, obj), DEFINITION_MAGAZINES, "<i")
    raw = watcher.read_at(obj + WEAPON_USED, 4) if magazines == (0,) else None
    used = -1.0 if raw is None else struct.unpack("<f", raw)[0]
    return int(round(CHARGE_ROUNDS * (1.0 - used))) if 0.0 <= used <= 1.0 else None


def weapon_trigger(watcher, obj):
    """Return the number of what the first trigger of the weapon at OBJ does while it is held, or None.
    TRIGGER_HELD (common.py) is the number of a trigger that fires on while it is held."""
    count, first = definition_field(watcher, weapon_kind(watcher, obj), DEFINITION_TRIGGERS, "<iI") or (0, 0)
    raw = watcher.read_at(first + TRIGGER_BEHAVIOR, 2) if count > 0 and first else None
    return None if raw is None else struct.unpack("<h", raw)[0]


def weapon_barred(watcher, obj):
    """Whether the weapon's flags were read and bar players from taking it."""
    flags = definition_field(watcher, weapon_kind(watcher, obj), DEFINITION_FLAGS, "<I")
    return flags is not None and bool(flags[0] & BARRED)


def lies_free(watcher, obj):
    """Whether the item is uncarried and either has no parent or is on a machine or crate."""
    parent, flags = watcher.read_at(obj + OBJECT_PARENT, 4), watcher.read_at(obj + ITEM_FLAGS, 4)
    if parent is None or flags is None or struct.unpack("<I", flags)[0] & ITEM_KEPT:
        return False
    parent = struct.unpack("<i", parent)[0]
    return parent == -1 or watcher.object_type(parent) in ITEM_HOLDERS


def blade_kinds(lying, places):
    """Return weapon kinds found near at least two places on a "blade" line, or near its only place.
    LYING contains (kind, index, place) triples. Each weapon counts toward every place within BLADE_MARK_RADIUS.
    With several places, this excludes a different kind of weapon an enemy drops near just one of them."""
    at = {}
    for kind, _, q in lying:
        at.setdefault(kind, set()).update(n for n, p in enumerate(places) if math.dist(q, p) <= BLADE_MARK_RADIUS)
    return {kind for kind, got in at.items() if got and len(got) >= min(2, len(places))}
