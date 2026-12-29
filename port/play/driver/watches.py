"""Define what the driver asks port/link.py to read from the running game and decode the results.

Start with WATCHES at the end of the file for the regular reads. LaterPlay.later_watch adds reads for the
current level's waits.

In link.py's notation, NAME= names a value for later reads. ->OFF follows a pointer. +[NAME&MASK]*SIZE adds
SIZE times that value under the mask, to select one record of a list. If all bits under the mask are set,
the read returns None. :floatN reads N floats and :N reads an
N-byte integer. Without such an ending the read is a 4-byte integer.
`reads` is the dictionary {place: value} that link.py returns for one sample.
It gives float values as bytes."""
import collections
import math
import struct

from driver import look


# ---- numbers of a read


def calls_of(thread):
    """What a script's thread is in, the innermost call first: [(kind, number)], "function" or "script" with its number,
    and "value" without one. A thread is one of linker/scripts.py's."""
    return [(*frame, None)[:2] for frame in thread.frames if frame]


def number(v):
    """Return a float from a number or the four bytes that link.py reads for a float.
    Return None for a missing or invalid reading, including NaN."""
    if isinstance(v, (bytes, bytearray)):
        v = struct.unpack("<f", v)[0] if len(v) == 4 else None
    return float(v) if isinstance(v, (int, float)) and not math.isnan(v) else None


def several(v, n):
    """n floats, or None where they were not read or one of them is no number."""
    v = struct.unpack("<%df" % n, v) if isinstance(v, (bytes, bytearray)) and len(v) == 4 * n else None
    return v if v and all(map(math.isfinite, v)) else None


def triple(v):
    """The three floats of a place or a direction, or None."""
    return several(v, 3)


# what an object's body and shield are at most, and what is left of each, as a share of that
Vitality = collections.namedtuple("Vitality", "most_body most_shield body shield")


def vitality(v):
    """An object's four floats of that kind, or None."""
    v = several(v, 4)
    return v and Vitality(*v)


# ---- objects in the game's pool and their definitions
POOL, POOL_SIZE = "g_object_headers->0x44", 2048
DEFINITIONS = "g_tag_instances"
DEFINITION_ENTRY_SIZE, DEFINITION_POINTER_OFFSET = 16, 8


def object_spec(handle):
    """Return the watch prefix for fields of the object named by a handle watch.
    The low 16 bits select a 12-byte header whose pointer at byte 8 leads to the object."""
    return POOL + "->8+[%s&0xffff]*12->" % handle


def definition_spec(kind):
    """Return the watch prefix for a definition selected by the low half of the object's type number."""
    return DEFINITIONS + "->%d+[%s&0xffff]*%d->" % (DEFINITION_POINTER_OFFSET, kind, DEFINITION_ENTRY_SIZE)


# Append these fields to an object_spec prefix. A unit's facing is where it looks.
# A vehicle's forward vector is part of its orientation.
PLACE_FIELD = "0x64:float3"
MIDDLE_FIELD = "0x30:float3"
FORWARD_FIELD = "0x70:float3"
FACING_FIELD = "0x18c:float3"
PARENT_FIELD = "0x14"
SEAT_FIELD = "0x1fc:2"
TEAM_FIELD = "0x138:2"
VITALITY_OFFSET = 0xe4      # also read directly from the object record in level7_top.py
VITALITY_FIELD = "0x%x:float4" % VITALITY_OFFSET

# ---- the first player's unit
UNIT_INDEX = "unit=g_player_records->0x44->0x2c"
UNIT = object_spec("unit")
PLACE, FACING = UNIT + PLACE_FIELD, UNIT + FACING_FIELD
VITALITY, TEAM = UNIT + VITALITY_FIELD, UNIT + TEAM_FIELD
# the numbers of the weapons in its right hand and in its left one, a byte each (unit_record.h), and two counts
# of a byte, the grenades of each kind
HELD, GRENADES = UNIT + "0x212:2", UNIT + "0x23e:2"
CHARGE_SPENT_LIMIT = 0.98   # at this fraction spent, count an energy weapon as empty
RIGHT, LEFT = 0, 8          # where in HELD each hand's number begins
WEAPON_SLOTS = 4
WEAPON_HANDLE_OFFSET = 0x218   # byte offset of slot 0 in the unit
WEAPON_HANDLE_SIZE = 4         # bytes per slot
# The pool reader in objects.py uses these fields for weapons on the ground.
CHARGE_SPENT, ROUNDS = 0x184, 0x22a
PARTS = 0x2c0               # magazine, trigger and barrel lists in the definition, each a count and a pointer
LOADED = 0xa                # maximum loaded rounds in the first magazine record

WeaponSpecs = collections.namedtuple("WeaponSpecs", "handle rounds spent")


def weapon_specs(i):
    """Return the watches for weapon slot i of the unit's four slots.
    Look up each watch in reads to get the handle, the first magazine's rounds and the fraction of
    charge spent. The round count packs two 16-bit counts, reserve first and loaded second
    (src/weapons/weapons.cpp). The fraction is 0 for an unused battery and 1 for a spent one.
    A weapon with a magazine can also use a battery."""
    name = "wp%d" % i
    weapon = object_spec(name)
    return WeaponSpecs("%s=%s0x%x" % (name, UNIT, WEAPON_HANDLE_OFFSET + WEAPON_HANDLE_SIZE * i),
                       weapon + "0x%x" % ROUNDS, weapon + "0x%x:float" % CHARGE_SPENT)


def magazine_specs(i):
    """Return three watches for the weapon in slot i.
    Look them up in reads to get the weapon definition number, its magazine count and the maximum
    number of rounds the first magazine holds."""
    name = "wd%d" % i
    definition = definition_spec(name)
    return ["%s=%s0x0" % (name, object_spec("wp%d" % i)), definition + "0x%x" % PARTS,
            definition + "0x%x->0x%x:2" % (PARTS + 4, LOADED)]


def charged(reads, i):
    """Whether the weapon in slot i fires from a charge: its definition has no magazine, or a first one that holds no
    rounds (the rule of weapon_has_ammunition). None when the magazine count is not read."""
    count, most = (reads.get(w) for w in magazine_specs(i)[1:])
    return None if not isinstance(count, int) else count <= 0 or most is not None and most & 0xffff == 0


def rounds(reads, blade=None):
    """The rounds in the unit's hands, of both weapons where it holds two, and the most of another it carries, as
    (held, other), each None when it is not read. What is left of an energy weapon's charge counts in hundredths. The
    weapon with the handle blade counts for nothing. The driver changes it for another only if that weapon
    has more than BLADE_FOR rounds."""
    held, now, other = reads.get(HELD), None, None
    if not isinstance(held, int):
        return None, None
    hands = held >> RIGHT & 0xff, held >> LEFT & 0xff
    for i in range(WEAPON_SLOTS):
        handle, both, spent = (reads.get(w) for w in weapon_specs(i))
        if not isinstance(handle, int) or handle & 0xffff == 0xffff or not isinstance(both, int):
            continue
        n = (both & 0xffff) + (both >> 16 & 0xffff)
        spent = number(spent)
        if not n and spent is not None and spent < CHARGE_SPENT_LIMIT and (spent > 0.0 or charged(reads, i)):
            n = max(1, int(100 * (1.0 - spent) + 0.5))
        if handle == blade:
            n = 0
        if i in hands:
            now = n + (now or 0)
        else:
            other = max(n, other or 0)
    return now, other


def weapon_held(reads, hand=RIGHT):
    """The handle of the weapon in the unit's right hand, or in its LEFT one; None for none."""
    held = reads.get(HELD)
    slot = held >> hand & 0xff if isinstance(held, int) else None
    return reads.get(weapon_specs(slot).handle) if slot is not None and slot < WEAPON_SLOTS else None


# what the unit sits in: an object's parent (slot_handler.h), the unit's seat there (units.cpp), and the
# parent's place, forward, up and velocity. A seated unit's own place is one in its vehicle
RIDE, RIDE_SEAT = "ride=" + UNIT + PARENT_FIELD, UNIT + SEAT_FIELD
RIDE_OBJECT = object_spec("ride")
RIDE_READS = [RIDE, RIDE_SEAT, RIDE_OBJECT + PLACE_FIELD, RIDE_OBJECT + FORWARD_FIELD,
              RIDE_OBJECT + "0x7c:float3", RIDE_OBJECT + "0x88:float3"]
# the vehicle's seats, by its definition: their count and their list, SEAT_SIZE each, the flags first
# (src/characters/unit_object_type.cpp); a seat with one of SEAT_CLOSED is no comrade's: a place to board from, or
# one that no player may take
RIDE_ROOM = ["ridekind=" + RIDE_OBJECT + "0x0"] + [
    definition_spec("ridekind") + "0x%x" % o for o in (0x1c8, 0x1cc)]
SEAT_SIZE, SEAT_CLOSED = 0xb0, 1 << 11 | 1 << 16

# ---- the level: how many trigger volumes it has and where their records are, a record's size, the four fields of its
# box (forward, up, corner, extent) and its kill number (with_volumes in level_state.py); the level's structure, and its
# scripts' globals
VOLUMES, VOLUME_RECORDS, VOLUME_SIZE = "g_scenario->0x108", "g_scenario->0x10c", 0x44
BOX_FIELDS, KILL_NUMBER = (0xc, 0x18, 0x24, 0x30), 0x40
STRUCTURE = "g_scenario_loaded_structure:2"
GLOBAL_VALUE_OFFSET = 0x20ec    # byte offset of script global 0's value
GLOBAL_SLOT_SIZE = 8            # bytes between successive values
# Script globals read on every sample, in watch order.
GLOBALS = (3, 6, 7, 9, 10, 13, 14, 15, 17, 18, 19, 20, 21, 22, 23, 24, 26, 27, 28, 29,
           30, 32, 33, 35, 36, 37, 43, 44, 54)
FLAG_COUNT = "g_scenario->0x1e0"
# cutscene flags of the third level
FLAGS = {28: "g_scenario->0x1e4->0x644:float3", 29: "g_scenario->0x1e4->0x67c:float3"}
# how many structure switches the level has, and how many are read
SWITCHES, SWITCH_RECORDS = "g_scenario->0x130", 12
SWITCH_SIZE, SWITCH_BYTES = 14, 3 * 2
DIFFICULTY = "g_current_game->0x132:2"
SCENE = "g_cutscene_globals->0x4"                       # whether a scene of the level plays: its byte at +5
CHECKPOINT = "g_game_state_globals+0x2518"               # the tick of the last checkpoint (game_state_memory.cpp)
# the volumes that kill (include/scripts/kill_volumes.h): one with a number other than -1 is enabled while
# that number's bit is clear. The game tests at most one kill volume per object per tick.
# Bipeds and creatures skip the test when their root object is at rest.
# Distributed clients skip the fatal falling damage to bipeds.
KILL_BITS = ("g_kill_volume_globals->0x0", "g_kill_volume_globals->0x4")


def box_spec(n, field):
    """Return the watch for one three-float field of trigger volume n's box."""
    return VOLUME_RECORDS + "->0x%x:float3" % (VOLUME_SIZE * n + field)


def kill_spec(n):
    """Return the watch for trigger volume n's kill number."""
    return VOLUME_RECORDS + "->0x%x:2" % (VOLUME_SIZE * n + KILL_NUMBER)


def global_spec(n):
    """Return the watch for script global n, including those read only during a level's waits."""
    return "g_hs_global_values->0x44->0x%x:2" % (GLOBAL_VALUE_OFFSET + GLOBAL_SLOT_SIZE * n)


def switch_spec(i):
    """Return the watch for the three two-byte fields that start switch i.
    They give the trigger volume, the structure the unit leaves and the structure it enters."""
    return "g_scenario->0x134->0x%x:%d" % (SWITCH_SIZE * i, SWITCH_BYTES)


# ---- the players after the first: each one's unit, where it is and looks; what it sits in, the seat, where that is (a
# seated unit's own place is one in its vehicle) and what that is on, for a gun is a thing of its own; and what the game
# offers it to use where it stands and looks (player_find_interaction_target)
OtherReads = collections.namedtuple("OtherReads", "index place facing ride seat ride_place ride_on offer")
OTHER_PADS = 2, 3, 4                                    # their gamepads


def other_specs(pad):
    """Return the watches for the player with that gamepad, as an OtherReads. A player's record has 0x21c bytes, and
    its part of the players' controls 0x94."""
    unit, ride = (object_spec("%s%d" % (name, pad)) for name in ("unit", "ride"))
    return OtherReads(index="unit%d=g_player_records->0x44->0x%x" % (pad, 0x2c + 0x21c * (pad - 1)),
                      place=unit + PLACE_FIELD, facing=unit + FACING_FIELD, ride="ride%d=" % pad + unit + PARENT_FIELD,
                      seat=unit + SEAT_FIELD, ride_place=ride + PLACE_FIELD, ride_on=ride + PARENT_FIELD,
                      offer="g_player_control_globals->0x%x" % (0x80 + 0x94 * (pad - 1)))


# devices by their script object number: doors, lifts and controls that a goal waits for or the log tells of. 467 is
# the third level's control. The device group watch at 0x718 reads the value of group 151.
# Each group occupies 12 bytes and its value starts at byte 4.
DEVICE = object_spec("d467")
DEVICE_VALUE = DEVICE + "0x140:float2"
DEVICES_WATCHED = (101, 215, 221, 222, 228, 229, 238, 242, 356, 359, 367, 370, 372, 385, 392,
                   393) + tuple(range(408, 419)) + (424, 425, 427, 439, 440, 445, 446, 464, 465, 470, 471)


DeviceSpecs = collections.namedtuple("DeviceSpecs", "handle place power position")


def script_object_specs(n):
    """Return the handle watch and object prefix for script object n."""
    name = "dv%d" % n
    return "%s=g_object_indices_by_name->0x%x" % (name, 4 * n), object_spec(name)


def device_specs(n):
    """Return watches for the device's handle, place, power and position (devices.cpp).
    Position measures progress through the device's position animation, normally from 0 to 1."""
    handle, obj = script_object_specs(n)
    return DeviceSpecs(handle, obj + PLACE_FIELD, obj + "0x134:float", obj + "0x140:float")


MiddleSpecs = collections.namedtuple("MiddleSpecs", "handle middle")


def middle_specs(n):
    """Return watches for the script object's handle and its center in world coordinates.
    The object's own position is relative to what it hangs on."""
    handle, obj = script_object_specs(n)
    return MiddleSpecs(handle, obj + MIDDLE_FIELD)


def parked_specs(n):
    """Return watches for the script vehicle's handle, position and forward direction."""
    handle, obj = script_object_specs(n)
    return handle, obj + PLACE_FIELD, obj + FORWARD_FIELD


# ---- object records read through Objects.pool and the level's vehicle and machine types
# The signed offset to the first node ends the part of the record needed by the moving platforms.
NODE_OFFSET = 0x116
OBJECT_PREFIX_SIZE = NODE_OFFSET + 2
NODE_SIZE = 13 * 4          # scale, three axes and position, in floats (geometry.axes_of)
VEHICLE_TYPES, MACHINE_TYPES = "g_scenario->0x7c", "g_scenario->0xb4"


def node_address(address, record):
    """Return the first node's address from its byte offset relative to the object."""
    return address + struct.unpack_from("<h", record, NODE_OFFSET)[0]


# ---- the actors (g_actors, include/ai/squads/squads.h)
ACTORS_WATCHED = 32
ACTOR_SIZE = 0x888
# what the actors know of (the pool g_prop_references; s_prop_node_view in slot_handler.h): its records, how
# many of them may be in use, the size of one, and in it the object, how well the actor sees that, and the next one the
# actor knows of (sights in enemies.py)
KNOWN, KNOWN_HIGH_WATER, KNOWN_SIZE = "g_prop_references->0x44", "g_prop_references->0x38", 0x3c
KNOWN_FIELDS = "<32xI3xB4xI"


ActorSpecs = collections.namedtuple("ActorSpecs", "used unit squad place team vitality")


def actor_specs(i):
    """Return watches for actor record i and its unit.
    They tell whether the record is in use, which unit and squad it names, and the unit's place, team and vitality."""
    obj = object_spec("ac%d" % i)
    offset = ACTOR_SIZE * i
    return ActorSpecs("g_actors->0x44->0x%x:2" % offset, "ac%d=g_actors->0x44->0x%x" % (i, offset + 0x18),
                      "g_actors->0x44->0x%x" % (offset + 0x30), obj + PLACE_FIELD, obj + TEAM_FIELD,
                      obj + VITALITY_FIELD)


def first_known(i):
    """Return the watch for the first record in the list of objects actor i knows about.
    The newest record comes first."""
    return "g_actors->0x44->0x%x" % (ACTOR_SIZE * i + 0x58)


# ---- the screens: the window manager's current screen of each watched window, the front one first, its number and the widget
# that has its focus; whether a menu or the campaign is on; and the film in front of them (g_movie_player_state: whether
# films can play, whether this one takes a button yet, its flags, and its handle)
MENU_WINDOWS = (0x40c, 0x3d4, 0x2f4, 0x618, 0x2bc, 0x1dc, 0x450, 0x19c, 0x15c, 0x11c, 0xdc, 0x9c, 0x34)
MENU_READS = [w for o in MENU_WINDOWS for w in ("g_window_manager+0x%x->0x70" % o,
                                                "g_window_manager+0x%x" % (o + 0x2c))]
GAME_STATE, MENU_STATE, CAMPAIGN_STATE = "g_current_game->0x8", 3, 1
FILM_READS = ("g_movie_player_state", "g_movie_player_state+0x8", "g_movie_player_state+0xc")


def read_film(reads):
    """Return "may end" if a button can end the film in front of the screens, or "goes on" if it cannot.
    Return None if the film state or handle is missing, films are disabled or the handle is zero.
    The game accepts a button only for a film opened with bit 1 set. If the film hides loading (bit 8),
    the byte at +3 must also show that loading is over."""
    state, flags, movie = (reads.get(w) for w in FILM_READS)
    if not isinstance(state, int) or not state & 0xff or not isinstance(movie, int) or not movie:
        return None
    flags = flags if isinstance(flags, int) else 0
    return "may end" if flags & 2 and (not flags & 0x100 or state >> 24 & 0xff) else "goes on"


WATCHES = ([UNIT_INDEX, PLACE, FACING, UNIT + MIDDLE_FIELD, VOLUMES,
            "d467=g_object_indices_by_name->0x74c", DEVICE_VALUE, DEVICE + PLACE_FIELD,
            "g_device_groups->0x44->0x718", "g_player_look_test_pitch"]
           + [VOLUME_RECORDS] + list(KILL_BITS)
           + [HELD, GRENADES] + [w for i in range(WEAPON_SLOTS) for w in (*weapon_specs(i), *magazine_specs(i))]
           + RIDE_READS + RIDE_ROOM + [POOL, VEHICLE_TYPES, MACHINE_TYPES, DEFINITIONS]
           + [VITALITY, STRUCTURE] + [global_spec(n) for n in GLOBALS]
           + [FLAGS[k] for k in sorted(FLAGS)] + [FLAG_COUNT, SWITCHES]
           + [switch_spec(i) for i in range(SWITCH_RECORDS)] + [DIFFICULTY, CHECKPOINT] + look.READS +
           [GAME_STATE, SCENE] + MENU_READS + list(FILM_READS)
           + [w for n in DEVICES_WATCHED for w in device_specs(n)]
           + [w for pad in OTHER_PADS for w in other_specs(pad)]
           + [TEAM] + [w for i in range(ACTORS_WATCHED) for w in actor_specs(i)]
           + [KNOWN, KNOWN_HIGH_WATER] + [first_known(i) for i in range(ACTORS_WATCHED)])
