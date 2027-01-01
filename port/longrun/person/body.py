"""The first player's own records in the game's memory at one moment: the place, the view, the weapons, what is in reach."""

import math
import struct

from person.reading import front_selection

# ---- the first player's controls, as player_control_build_action reads and writes them. Their record begins CONTROL_FIRST bytes
# into the globals. The offsets in it are those of the unit, the actions asked for, the view, the grenade and what is in reach.
CONTROL, CONTROL_FIRST = "g_player_control_globals", 0x14
CONTROL_SIZE = 0x94                                     # sizeof(s_player_control_action_state)
CROUCH, JUMP, STRIKE = 1 << 0, 1 << 1, 1 << 4           # three of the actions
UNIT_INDEX, ACTION_BUTTONS, FACING_YAW, NEXT_GRENADE_INDEX = 0, 4, 0x10, 0x2c
OFFER, TARGET = 0x6c, 0x70                              # action offered for holding E and its target object
USE, FREE_SEAT, TURN_OVER = 3, 5, 8                     # use a switch, take an empty seat, right a vehicle
SCORES = "g_game_engine_local_state"                    # how far the list of scores is open, a byte a player

# ---- the game's things
OBJECT_HEADER = struct.Struct("<HxB4xI")    # Identifier, type and address in s_object_header_datum.
OBJECT_ADDRESS_OFFSET = OBJECT_HEADER.size - 4  # The address is the last 32-bit word.
OBJECTS, POOL_HIGH_WATER, POOL_DATA = "g_object_headers", 0x38, 0x44
WEAPON, VEHICLE, SWITCH = 2, 1, 8                       # three of the kinds
PARENT, PLACE, ROOF, VELOCITY = 0x14, 0x64, 0x7c, 0x88  # carrier, position, up vector and velocity
BODY_READ_SIZE = 0x250                                  # Only the first part of the unit record is read.
# In that record: the flags, the seat, the weapon slots of the right and the left hand, the four weapons, the grenades by kind.
FLAGS, SITS, HELD, WEAPONS, GRENADES = 0x134, 0x1fc, 0x212, 0x218, 0x23e        # s_unit_record in include/characters/unit_record.h
LIGHT = 1 << 29                                         # (the flag of a body whose light is on)
ROUNDS, CHARGE_SPENT = 0x22a, 0x184                     # reserve and loaded rounds, and the share of a charge spent
IGNORED_BODY, BARREL_WORKS = 0x14c, 0x1a5               # body ignored for a while after a drop, barrel state (0 when idle)
TURNS_GROUP = 0x13c                                     # in a switch's: the group of things it turns
GROUPS, GROUP_SIZE = "g_device_groups", 12
GROUP_FLAGS, GROUP_STATE_SIZE = 2, 6                    # s_device_group flags and value, excluding initial_value

# ---- each kind has a tag, the game's record of its definition
DEFINITIONS = "g_tag_instances"
TAG_INSTANCE_SIZE, TAG_DATA_OFFSET = 16, 8  # s_tag_instance in include/main/globals.h
KIND_FLAGS, EITHER_HAND = 0x12c, 1 << 22                # a weapon's flags, and the one of a kind for either hand, as
                                                        # unit_get_weapon_pickup_options reads it
VEHICLE_TYPE, DRIVEN = 0x1f0, (0, 1, 4)                 # a vehicle's type, and the types that go over land

NAMES = (CONTROL, SCORES, OBJECTS, GROUPS, DEFINITIONS)     # (each must be in the image)


class Reading:
    """A snapshot of the first player. Check there before using the control, body or vehicle fields.
    The tick, screen, row and score display are read even when the player has no body.

    across, up: the view in degrees.
    offer, seat, target: what holding E would do now, the seat if it is one, and the object's handle.
    rides, sits: the handle of what carries the player, or -1, and the seat there.
    right, left: the slot in weapons that each hand holds, below 0 for an empty hand.
    rounds: what rounds() gives for each slot of weapons."""

    def __init__(self, game):
        m = game.memory
        self.tick = game.tick
        _, self.screen, self.row = front_selection(game)
        self.scores = (m.bytes(m.at(SCORES), 1) or b"\0")[0]
        self.watched = getattr(game, "watched", -1)     # a thing the script follows, whether the game offers it or not
        base, self.objects = m.word(m.at(CONTROL)), m.pointed(OBJECTS, POOL_DATA)
        control = m.bytes(base + CONTROL_FIRST, CONTROL_SIZE) if base else None
        self.unit = struct.unpack_from("<i", control, UNIT_INDEX)[0] if control else -1
        self.address = thing(m, self.objects, self.unit)
        body = m.bytes(self.address, BODY_READ_SIZE) if self.address else None
        self.there = bool(body)
        if body:
            self.read_control(control)
            self.read_body(m, body)
            self.read_ride(m)
            watched_address = thing(m, self.objects, self.watched)
            self.roof = roof(m, watched_address)
            self.switched = switched(m, watched_address)

    def read_control(self, control):
        """What the player asks for and is offered: the buttons, the view, the next grenade, the zoom, a seat or a switch."""
        self.actions, = struct.unpack_from("<I", control, ACTION_BUTTONS)
        self.across, self.up = (math.degrees(a) for a in struct.unpack_from("<2f", control, FACING_YAW))
        self.grenade_kind, self.zoom = struct.unpack_from("<2h", control, NEXT_GRENADE_INDEX)
        self.offer, self.seat = struct.unpack_from("<2h", control, OFFER)       # seat number for a seat offer
        self.target, = struct.unpack_from("<i", control, TARGET)

    def read_body(self, m, body):
        """The player's own unit: where it is, its horizontal speed, and what it carries."""
        self.rides, = struct.unpack_from("<i", body, PARENT)
        self.sits, = struct.unpack_from("<h", body, SITS)
        self.place = struct.unpack_from("<3f", body, PLACE)
        self.speed = math.hypot(*struct.unpack_from("<2f", body, VELOCITY))
        self.light = bool(struct.unpack_from("<I", body, FLAGS)[0] & LIGHT)
        self.right, self.left = struct.unpack_from("<2b", body, HELD)
        self.weapons = struct.unpack_from("<4i", body, WEAPONS)
        self.grenades = tuple(body[GRENADES:GRENADES + 2])
        self.rounds = [rounds(m, thing(m, self.objects, w)) for w in self.weapons]

    def read_ride(self, m):
        """The vehicle the player sits in: where it is, and whether its gun is at work."""
        ride = m.bytes(thing(m, self.objects, self.rides), WEAPONS + 4) if self.rides != -1 else None
        self.ride_place = struct.unpack_from("<3f", ride, PLACE) if ride else None
        gun = thing(m, self.objects, struct.unpack_from("<i", ride, WEAPONS)[0]) if ride else None
        self.gun_works = bool(gun and m.word(gun + BARREL_WORKS, "<B"))

    def loaded(self, hand):
        """Return loaded rounds minus charge spent, or None for an empty hand or unreadable round counts.
        An unreadable charge counts as zero. With no rounds loaded, the value falls from zero as the battery drains."""
        slot = self.right if hand == "right" else self.left
        return round(self.rounds[slot][1] - self.rounds[slot][2], 3) if slot >= 0 and self.rounds[slot] else None


def thing(memory, table, handle):
    """Return the object's address or None. The low 16 bits of the handle select a table slot.
    The upper 16 bits identify the occupant and are not checked. A reused slot can give another object's address."""
    if not table or handle in (None, -1):
        return None
    header = table + (handle & 0xffff) * OBJECT_HEADER.size
    return memory.word(header + OBJECT_ADDRESS_OFFSET)


def roof(memory, address):
    """How far a thing's upper side points up: 1 upright, -1 on its back; None for no thing."""
    return memory.word(address + ROOF + 8, "<f") if address else None


def switched(memory, address):
    """Return the flags and current value of the switch's device group as raw bytes.
        Return None for no object address, a missing or 0xffffffff group handle, or a failed read of the state bytes.
        The group table pointer must be readable.
        The slot's salt is not checked. A reused slot can give another group's state."""
    group = memory.word(address + TURNS_GROUP) if address else None
    if group in (None, 0xffffffff):
        return None
    record = memory.pointed(GROUPS, POOL_DATA) + (group & 0xffff) * GROUP_SIZE
    return memory.bytes(record + GROUP_FLAGS, GROUP_STATE_SIZE)


def definition(memory, record):
    """Read the definition index from the first two bytes of the object record and return its tag's address."""
    table = memory.word(memory.at(DEFINITIONS))
    index, = struct.unpack_from("<H", record)
    return memory.word(table + TAG_INSTANCE_SIZE * index + TAG_DATA_OFFSET)


def rounds(memory, address):
    """Return (reserve rounds, loaded rounds, charge spent), or None if the round counts are unreadable."""
    raw = memory.bytes(address + ROUNDS, 4) if address else None
    return struct.unpack("<2h", raw) + (memory.word(address + CHARGE_SPENT, "<f") or 0.0,) if raw else None
