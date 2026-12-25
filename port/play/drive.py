# port/play/drive.py: a driver that walks the player's unit through a level
# by pushes of the move stick, appended to a run's followed gamepad script
# (port/runtime's HALO2_PORT_GAMEPAD_SCRIPT_FOLLOW), from what each of
# port/link.py's samples reads of the running game (its --watch places and
# its script threads). run.py --drive names this file to link.py's
# --sample-module, which loads it once and calls its sample(view) after each
# sample; the driver itself (class Driver) is loaded again whenever this
# file changes, keeping what it knows, so a driver put right reaches a run
# that is going. test.py walks it through a made-up world with no game.
#
# It knows the campaign's second to seventh levels by their counts of
# trigger volumes. On the second (7 volumes) the kept script's
# own steps play, and the driver may step into the device test's box
# (volume 5) in place of their last legs to it. From the third on it walks
# by itself, from goal to goal: a goal is a trigger volume the level's
# scripts wait for, or a state of a script or a device, in the order the
# level asks for them (GOALS and its like). To each it takes a known way,
# places written down here, then a straight walk at the box's middle, then a
# search over a grid of cells in which a step that does not arrive shuts
# that edge. By the way it fights, goes back to cover until its shield is
# full, takes up weapons, rides, and presses what is to be pressed; between
# levels and at the menus it presses the buttons the screen in front asks
# for. The rules are described in port/play/README.md, "The driver". Python
# 3, standard library only; it writes places, distances, ticks and counts to
# its log, nothing of the game's data.

import heapq
import importlib.util
import math
import os
import re
import struct
import sys
import traceback

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import later            # noqa: E402  (the eighth to the fifteenth level)
import second           # noqa: E402  (the second player of a campaign for two)


# The reads, as port/link.py --watch places (link.py's own form: NAME=
# names a value later places use, ->OFF follows a pointer, :floatN and :N
# read N floats or an N-byte integer).
UNIT_INDEX = "unit=g_player_records->0x44->0x2c"            # the first player's unit, by its index
UNIT = "g_object_headers->0x44->8+[unit&0xffff]*12->"       # the first player's unit (the objects' pool)
DEVICE = "g_object_headers->0x44->8+[d467&0xffff]*12->"    # the next level's device 467
PLACE, FACING, VITALITY = UNIT + "0x64:float3", UNIT + "0x18c:float3", UNIT + "0xe4:float4"
# the weapons the unit carries: the number of the one in its hand (+0x212, include/unit_weapon_views.h),
# its four weapons' handles (+0x218), and of each the rounds left and those loaded (src/weapons.cpp: the first
# magazine at +0x224, its two counts at +6 and +8) and the share of an energy weapon's charge that is spent (+0x184,
# which weapon_drain_battery adds each shot's to: 0 for a weapon with a magazine, 1 for a spent one)
HELD = UNIT + "0x212:2"
GRENADES = UNIT + "0x23e:2"             # two counts of a byte: the grenades of each kind the unit holds


def weapon_specs(i):
    return ["wp%d=%s0x%x" % (i, UNIT, 0x218 + 4 * i)] + \
        ["g_object_headers->0x44->8+[wp%d&0xffff]*12->%s" % (i, w) for w in ("0x22a", "0x184:float")]


def magazine_specs(i):
    """Of a weapon the unit carries, its definition's number, how many magazines the definition has (+0x2c0,
    src/weapons.cpp; the tags' table, 16 bytes each, their data at +8) and the most rounds loaded of the first."""
    return ["wd%d=g_object_headers->0x44->8+[wp%d&0xffff]*12->0x0" % (i, i)] + [
        "g_tag_instances->8+[wd%d&0xffff]*16->%s" % (i, w) for w in ("0x2c0", "0x2c4->0xa:2")]


def charged(reads, i):
    """Whether a weapon the unit carries fires from a charge, by its definition: no magazine, or a first one that holds no
    rounds (weapon_has_ammunition's own rule). None when it is not read."""
    count, most = (reads.get(w) for w in magazine_specs(i)[1:])
    return None if not isinstance(count, int) else count <= 0 or most is not None and most & 0xffff == 0


def rounds(reads, blade=None):
    """The rounds of the weapon in the unit's hand and the most of another it carries, as (held, other), each
    None when it is not read. An energy weapon has none: what is left of its charge counts in hundredths, by the
    game's own rule for one that can fire (weapon_has_ammunition: no magazine in its definition, or rounds in the first).
    (Read before the play has begun every one reads 0, like a dry weapon, and one in the second place was never changed to:
    link.py gives a float as its four bytes, and this took a number only.) The weapon with the handle blade counts for
    nothing: a dry one is changed for a fallen enemy's, and so is a blade."""
    held, now, other = reads.get(HELD), None, None
    if not isinstance(held, int):
        return None, None
    for i in range(4):
        handle, both, spent = (reads.get(w) for w in weapon_specs(i))
        if not isinstance(handle, int) or handle & 0xffff == 0xffff or not isinstance(both, int):
            continue
        n = (both & 0xffff) + (both >> 16 & 0xffff)
        spent = f1(spent)
        if not n and spent is not None and spent < 0.98 and (spent > 0.0 or charged(reads, i)):
            n = max(1, int(100 * (1.0 - spent) + 0.5))
        if handle == blade:
            n = 0
        if i == held & 0xff:
            now = n
        else:
            other = max(n, other or 0)
    return now, other


def weapon_held(reads):
    """The handle of the weapon in the unit's hand, or None."""
    held = reads.get(HELD)
    return reads.get(weapon_specs(held & 0xff)[0]) if isinstance(held, int) and held & 0xff < 4 else None


VOLUMES = "g_scenario->0x108"                         # the scenario's trigger volume count
DEVICE_VALUE = DEVICE + "0x140:float2"
VOLUME_COUNT_WATCHED = 132     # (the third level has 52, the fourth 132)
VOLUMES3 = 52
BOX_FIELDS = (0xc, 0x18, 0x24, 0x30)                # forward, up, corner, extent (0x44 bytes a volume)
# script globals (the pool's 8-byte entries from 0x20ec: 0x20ec + 8 N), by number
GLOBALS = dict((n, 0x20ec + 8 * n) for n in (3, 6, 7, 9, 10, 13, 14, 15, 17, 18, 19, 20, 21, 22, 23, 24, 26, 27, 28, 29, 30, 32, 33, 35, 36, 37, 43, 44,
                                                      54))
STRUCTURE = "g_scenario_loaded_structure:2"                            # the structure's index (script function 510's)
FLAGS = {28: "g_scenario->0x1e4->0x644:float3", 29: "g_scenario->0x1e4->0x67c:float3"}   # cutscene flags
SWITCHES = "g_scenario->0x130"                        # the structure switch records' count (0xe bytes each)
SWITCH_RECORDS = 12


# the campaign's difficulty (the game options' short at +0x132: 0 easy to 3 legendary)
# the menus: the window manager's current screen of each window, front one first, its number (+0x70) and the widget
# that has its focus (+0x2c from the window's place; include and offsets as port/longrun/evening.py has them); whether a menu
# (3) or the campaign (1) is on
MENU_WINDOWS = (0x40c, 0x3d4, 0x2f4, 0x618, 0x2bc, 0x1dc, 0x450, 0x19c, 0x15c, 0x11c, 0xdc, 0x9c, 0x34)
MENU_READS = [w for o in MENU_WINDOWS for w in ("g_window_manager+0x%x->0x70" % o, "g_window_manager+0x%x" % (o + 0x2c))]
GAME_STATE, MENU_STATE, CAMPAIGN_STATE = "g_current_game_options->0x8", 3, 1
# what each screen on the way to a level gets: a button, and the row its list's focus is moved to first, by the way asked for
# (MENU_WAYS: a new profile's first level, the saved game of a kept profile, or the level its level list opens on; "easy" and
# the others: the difficulty's row; None: the row it opens on). A dialog gets A
MENU_WAYS = ("new", "saved", "levels", "shared", "shared-kept")
MENUS = {0x9: ("title screen", "start-button", None), 0xa: ("choose profile", "a-button", (0, 1, 1)),
         0xa7: ("profile name keyboard", "start-button", None), 0x6: ("main menu", "a-button", (0, 0, 0)),
         0xda: ("campaign options", "a-button", (0, 0, 1)), 0xb: ("select level", "a-button", None),
         0xc: ("choose difficulty", "a-button", "difficulty"), 0xd1: ("the campaign's wait", "a-button", None),
         0x7: ("a dialog", "a-button", None), 0x8: ("a dialog", "a-button", None), 0xf0: ("a dialog", "a-button", None),
         # (where the program has its network ports: its first row is not to sign in)
         0x14: ("the question whether to sign in", "a-button", None)}
MENU_LEVELS = ("easy", "normal", "heroic", "legendary")
# the way "shared", two new players' campaign on one copy: the lobby of the main menu's split screen entry, switched to the
# campaign. (screen, gamepad, button, the row its list's focus is moved to first), in their order; "difficulty": the row of the one
# asked for, which with none asked for leaves its screens out; "level": the row of the one the resume option names, the same way. The
# lobby's two entries stand side by side and are no list: a d-pad press there is answered by the focus going to another widget.
# "shared-kept" is the same for two kept profiles: each takes the list's second row, behind the new one (it leaves out a profile that is
# signed in already), and the screens for a new one stay out
MENU_COUNT = 45.0       # seconds the lobby's countdown and the level's loading are given before its start is pressed again
SHARED_NAMES = {0x1e: "sign-in", 0x26: "the new profile", 0xe: "lobby", 0x17: "lobby's settings"}
SHARED = ((0x9, 1, "start-button", None), (0xa, 1, "a-button", 0), (0xa7, 1, "start-button", None), (0x6, 1, "a-button", 2),
          (0x1e, 2, "a-button", None), (0xa, 2, "a-button", 0), (0xa7, 2, "start-button", None), (0x26, 2, "b-button", None),
          (0x1e, 1, "a-button", None), (0xe, 1, "dpad-right", None), (0xe, 1, "a-button", None), (0x17, 1, "a-button", 3),
          (0xe, 1, "a-button", "level"), (0x17, 1, "a-button", "level 0"), (0xb, 1, "a-button", "level"),
          (0xe, 1, "a-button", "difficulty"), (0x17, 1, "a-button", "difficulty 1"), (0xc, 1, "a-button", "difficulty"),
          (0xe, 1, "dpad-left", None), (0xe, 1, "a-button", None))
# seconds a screen is up before its press, and from a press that changed nothing to the next one; the title takes no start
# before tick 215
MENU_SHOWN, MENU_AGAIN, MENU_TITLE = 1.5, 15.0, 215
# the profile list can be filled anew between the look at its focus and the press, on a busy machine: the press then falls on
# its first row, a new profile, which has no saved game, and the name keyboard comes up. On the way of a kept profile that
# keyboard gets B, which leads back to the title; the list behind that is then left up for so many seconds before the press
MENU_LATE = 8.0
# ticks after which a press the game has read shows on the screen at any frame rate, and seconds after which one that the
# runtime never reports is given up (Driver.menu_taken)
MENU_PASS, MENU_LOST = 25, 60.0
DIFFICULTY = "g_current_game_options->0x132:2"
# the film in front of the screens (g_movie_player_state, include/globals.h: whether films can play, whether this one takes a button
# yet, its flags, and its handle, null when none plays), and the seconds from one press that is to end it to the next
FILM_READS = ("g_movie_player_state", "g_movie_player_state+0x8", "g_movie_player_state+0xc")
FILM_AGAIN = 2.0
# whether a scene of the level plays: the byte at +5 of the game's record of it (as port/longrun/evening.py reads it)
SCENE = "g_cutscene_globals->0x4"
SCENE_OVER = 4.0        # seconds without one after the button that skips the third level's opening scene: the play is on
# the game's tick of its last checkpoint (the saved states' record, src/game_state_memory.cpp 0x123e20): a quit writes
# that state, and a unit killed goes back to it
CHECKPOINT = "g_allocator_storage+0x2518"
# devices by their object name (the scenario's names, 4-byte object handles from g_object_indices_by_name): the ones the
# next level's scripts power or move between volume 7 and the structure switch (script 338 powers 417 once
# the player has been in volumes 9 and 10), with their place, position and power (the device's
# +0x134 and +0x140, src/devices.cpp)
# (the doors, the lift and the car of the structure 3 too: script 373 opens 424, script 376 shuts it
# behind the player, opens 425 beyond, and waits for the player within 4 of 427; 410 is the lift, 413 the car)
# (and the sixth level's: the lift down from its upper rooms, its first doors, and the two of the room below)
DEVICES_WATCHED = (101, 215, 221, 222, 228, 229, 238, 242, 356, 359, 367, 370, 372, 385, 392, 393) + tuple(range(408, 419)) + (424, 425, 427, 439, 440, 445, 446, 464, 465, 470, 471)


def device_specs(n):
    obj = "g_object_headers->0x44->8+[dv%d&0xffff]*12->" % n
    return ["dv%d=g_object_indices_by_name->0x%x" % (n, 4 * n), obj + "0x64:float3", obj + "0x134:float", obj + "0x140:float"]


# the actors (the game's pool g_actors, 0x888 bytes a record, include/squads.h): for each of the first
# ACTORS_WATCHED records its first word (nonzero while the record is in use), its unit (+0x18), its squad
# (+0x30), and that unit's place and team (+0x138, include/slot_handler.h), and its vitality
# (the player's own four numbers: body and shield, most and now); the player's own team beside them
ACTORS_WATCHED = 32
TEAM = UNIT + "0x138:2"


def actor_specs(i):
    obj = "g_object_headers->0x44->8+[ac%d&0xffff]*12->" % i
    return ["g_actors->0x44->0x%x:2" % (0x888 * i), "ac%d=g_actors->0x44->0x%x" % (i, 0x888 * i + 0x18),
            "g_actors->0x44->0x%x" % (0x888 * i + 0x30), obj + "0x64:float3", obj + "0x138:2", obj + "0xe4:float4"]


# what the unit sits in: an object's parent is at its +0x14 (include/slot_handler.h), a unit's seat there at
# +0x1fc (src/units.cpp, unit_seat_find_seated_child), its place, forward, up and velocity from +0x64, +0x70, +0x7c and +0x88. A
# seated unit's own place is one in its vehicle, so the vehicle's is taken. The pool of all objects (12 bytes a head:
# salt, flags, sort, 1 for a vehicle, and the object's address at +8) and the level's vehicle types (0x28 bytes each,
# their tag at +4) are read when one to drive is looked for
POOL, POOL_SIZE, VEHICLE_TYPES = "g_object_headers->0x44", 2048, "g_scenario->0x7c"
MACHINE_TYPES = "g_scenario->0xb4"
# the definition of the seventh level's blade, the fifth of its weapon types
BLADE_TYPE = "g_scenario->0x9c->0xa4"
RIDE, RIDE_SEAT = "ride=" + UNIT + "0x14", UNIT + "0x1fc:2"
RIDE_READS = [RIDE, RIDE_SEAT] + ["g_object_headers->0x44->8+[ride&0xffff]*12->0x%x:float3" % o for o in (0x64, 0x70, 0x7c, 0x88)]
# and its seats, by its definition (their count at +0x1c8 and their list at +0x1cc, 0xb0 bytes each, the flags first: src/unit_object_type.cpp's
# UNIT_SEATS), and the flags of one that is no comrade's: a place to board from, and one that no player may take (vehicle_seat_can_take_unit)
RIDE_ROOM = ["ridekind=g_object_headers->0x44->8+[ride&0xffff]*12->0x0"] + ["g_tag_instances->8+[ridekind&0xffff]*16->0x%x" % o for o in (0x1c8, 0x1cc)]
SEAT_SIZE, SEAT_CLOSED = 0xb0, 1 << 11 | 1 << 16


# what an actor sees: its references to the objects it knows of (include/props.h: the pool g_prop_references,
# 0x3c bytes each, chained from the actor's +0x58 by their +0x2c): the object (+0x20) and four bytes at +0x24,
# whose last is how well the actor sees it now (0: not at all; src/actor_threat_assessment.cpp takes under 1 for not
# visible). The first SIGHT_DEPTH of each actor's are read: the one whose object is the player's unit says
# whether a wall is in between. (The newest comes first, and where friends fight beside the unit an enemy knows
# of a dozen objects and more: with 8 read, most enemies of the first runs gave no answer)
SIGHT_DEPTH = 20


def sight_specs(i):
    """Actor i's chain: its first reference, then for each of SIGHT_DEPTH its object, its state and the next."""
    ref = "g_prop_references->0x44->0x%x+[p%dr%d&0xffff]*60"
    got = ["p%dr0=g_actors->0x44->0x%x" % (i, 0x888 * i + 0x58)]
    for k in range(SIGHT_DEPTH):
        got += [ref % (0x20, i, k), ref % (0x24, i, k)]
        if k + 1 < SIGHT_DEPTH:
            got.append(("p%dr%d=" % (i, k + 1)) + ref % (0x2c, i, k))
    return got


def sight(reads, i):
    """How well actor i sees the player's unit (0: not at all), -1 when its chain ends without the unit (it
    knows nothing of it), or None when that is not read or the chain is longer than what is read of it."""
    unit = reads.get(UNIT_INDEX)
    if not isinstance(unit, int) or unit & 0xffff == 0xffff:
        return None
    specs = sight_specs(i)
    for k in range(SIGHT_DEPTH):
        here = reads.get(specs[0] if k == 0 else specs[3 * k])
        if not isinstance(here, int):
            return None
        if here & 0xffff == 0xffff:
            return -1
        what, state = reads.get(specs[3 * k + 1]), reads.get(specs[3 * k + 2])
        if not isinstance(what, int) or not isinstance(state, int):
            return None
        if what & 0xffffffff == unit & 0xffffffff:
            return state >> 24 & 0xff
    return None


def box_spec(n, field):
    return "g_scenario->0x10c->0x%x:float3" % (0x44 * n + field)


# the volumes that kill (kill_volume_is_object_inside in src/biped_lunge_and_ragdoll.cpp, include/kill_volumes.h): a trigger volume
# with a number at +0x40 other than -1 kills a unit inside it while that number's bit is clear (all are clear
# as a level starts; the level's scripts set and clear them); the game tests one of them a tick, in turn
KILL_BITS = ("g_kill_volume_globals->0x0", "g_kill_volume_globals->0x4")


def kill_spec(n):
    return "g_scenario->0x10c->0x%x:2" % (0x44 * n + 0x40)


def global_spec(n):
    return "g_hs_global_values->0x44->0x%x:2" % GLOBALS[n]


def switch_spec(i):
    return "g_scenario->0x134->0x%x:6" % (0xe * i)


# how the game turns the view (src/input_gamepads.cpp, input_gamepad_mapping.cpp and player_control_read_gamepad): each axis of
# the look stick loses a dead zone; the two together are stretched from the stick's round to a square; what is left goes
# through a curve (the player settings' values at +0x78, so many as +0x74 says, evenly spaced) to a share of the
# player's look speed (degrees a second, to the side and up); and an axis held past the threshold at +0x48 speeds up
# over the time at +0x4c (+0x54 for up and down) to the number after it. How long each has been held is in the
# player's control record. All are read from the running game; none is written down here.
LOOK_SETTINGS = "g_globals_tag->0xf4->"
LOOK_COUNT, LOOK_RAMPS = LOOK_SETTINGS + "0x74:2", (LOOK_SETTINGS + "0x48:float3", LOOK_SETTINGS + "0x54:float2")
LOOK_POINTS = 16                                    # so many of the curve's values are read, four at a time
LOOK_CURVE = [LOOK_SETTINGS + "0x78->0x%x:float4" % (16 * i) for i in range(LOOK_POINTS // 4)]
LOOK_SPEED, LOOK_HELD = "g_input_gamepad_globals+0x0:float2", "g_player_control_globals->0x8c:float2"
LOOK_VIEW = "g_player_control_globals->0x24:float2"                 # the view's own yaw and pitch there, in radians
# its aim help: near a target the view turns by 1 less the first of these times how near (the second is the share of the
# target's own movement that is added)
LOOK_HELP = LOOK_SETTINGS + "0x0:float2"
LOOK_READS = [LOOK_VIEW, LOOK_HELP, LOOK_COUNT] + list(LOOK_RAMPS) + LOOK_CURVE + [LOOK_SPEED, LOOK_HELD]
STICK_DEAD = 9000.0 / 32767.0                       # the dead zone (src/input_gamepads.cpp)


def floats(v, n):
    """n floats of a read (its bytes, or the numbers), or None."""
    if isinstance(v, (bytes, bytearray)) and len(v) == 4 * n:
        v = struct.unpack("<%df" % n, v)
    if not isinstance(v, (list, tuple)) or len(v) != n or any(x != x or abs(x) > 1e6 for x in v):
        return None
    return tuple(v)


class Look:
    """The game's own rule for the look stick, from its settings as they are read (None where they are not)."""

    def __init__(self, curve, threshold, ramps, speed, help_=(0.0, 0.0)):
        self.curve, self.threshold, self.ramps, self.speed = curve, threshold, ramps, speed
        self.near = 1.0 - min(0.9, max(0.0, help_[0]))      # what is left of the speed right at a target

    @classmethod
    def read(cls, reads):
        n = reads.get(LOOK_COUNT)
        yaw, pitch, speed = (floats(reads.get(k), m) for k, m in ((LOOK_RAMPS[0], 3), (LOOK_RAMPS[1], 2),
                                                                  (LOOK_SPEED, 2)))
        if not isinstance(n, int) or not 2 <= n <= LOOK_POINTS or None in (yaw, pitch, speed):
            return None
        curve = []
        for k in range((n + 3) // 4):
            four = floats(reads.get(LOOK_CURVE[k]), 4) if 4 * k + 4 <= n else None
            if four is None:                        # (the last four may run past the curve's end)
                raw = reads.get(LOOK_CURVE[k])
                m = min(4, n - 4 * k)
                four = floats(raw[:4 * m], m) if isinstance(raw, (bytes, bytearray)) and len(raw) >= 4 * m else \
                    floats(raw[:m], m) if isinstance(raw, (list, tuple)) and len(raw) >= m else None
            if four is None:
                return None
            curve += four
        if min(speed) <= 0.0 or max(speed) > 1000.0 or curve[-1] <= 0.0 or min(yaw[1], pitch[0]) < 0.0:
            return None
        return cls(curve[:n], yaw[0], (yaw[1:3], pitch), speed, floats(reads.get(LOOK_HELP), 2) or (0.0, 0.0))

    def share(self, v):
        """The curve at a deflection of 0 to 1 (player_control_sample_response_curve)."""
        at = min(1.0, max(0.0, v)) * (len(self.curve) - 1)
        i = min(int(at), len(self.curve) - 2)
        return self.curve[i] + (self.curve[i + 1] - self.curve[i]) * (at - i)

    def turn(self, axis, v, seconds, held=0.0):
        """The degrees that axis (0 to the side, 1 up) turns with the deflection v (past the dead zone) for so long."""
        long, most = self.ramps[axis]
        if abs(v) < self.threshold:
            extra = 0.0
        elif long <= 0.0:
            extra = (most - 1.0) * seconds
        else:
            def area(t):
                return t * t / (2.0 * long) if t < long else t - long / 2.0
            extra = (most - 1.0) * (area(held + seconds) - area(held))
        return self.share(abs(v)) * self.speed[axis] * (seconds + extra)

    def least(self, axis, degrees, held=0.0, most=3.0):
        """The seconds the axis takes for so many degrees at full deflection."""
        low, high = 0.0, most
        for _ in range(24):
            mid = (low + high) / 2.0
            low, high = (mid, high) if self.turn(axis, 1.0, mid, held) < degrees else (low, mid)
        return high

    def deflection(self, axis, degrees, seconds, held=0.0):
        """The deflection past the dead zone (0 to 1) that turns the axis so many degrees in that time."""
        low, high = 0.0, 1.0
        for _ in range(20):
            mid = (low + high) / 2.0
            low, high = (mid, high) if self.turn(axis, mid, seconds, held) < degrees else (low, mid)
        return high

    @staticmethod
    def stick(x, y):
        """Where the stick is pushed for those two deflections past the dead zone (signs kept): a push on both axes is
        stretched twice on the way in, by input_apply_layouts and, over a tenth on each, by player_control_read_gamepad."""
        ax, ay = abs(x), abs(y)
        if max(ax, ay) <= 0.0:
            return 0.0, 0.0
        slope = min(ax, ay) / max(ax, ay)
        once = math.sqrt(1.0 + slope * slope)
        by = once * once if min(ax, ay) > 0.1 * once else once
        return tuple(0.0 if v == 0.0 else math.copysign(STICK_DEAD + (1.0 - STICK_DEAD) * min(1.0, abs(v) / by), v)
                     for v in (x, y))

    def push(self, ex, ey, least, held=(0.0, 0.0)):
        """The push that turns the view by ex and ey degrees on both axes at once: (the deflections past the dead zone,
        its seconds, no fewer than least)."""
        seconds = max([least] + [self.least(k, abs(e), held[k]) for k, e in enumerate((ex, ey)) if abs(e) > 0.05])
        return tuple(0.0 if abs(e) <= 0.05 else math.copysign(self.deflection(k, abs(e), seconds, held[k]), e)
                     for k, e in enumerate((ex, ey))), seconds


WATCHES = ([UNIT_INDEX, PLACE, FACING, UNIT + "0x30:float3", VOLUMES,
            "d467=g_object_indices_by_name->0x74c", DEVICE_VALUE, DEVICE + "0x64:float3", "g_device_groups->0x44->0x718", "g_player_look_test_pitch"]
           + [box_spec(n, f) for n in range(VOLUME_COUNT_WATCHED) for f in BOX_FIELDS]
           + [kill_spec(n) for n in range(VOLUME_COUNT_WATCHED)] + list(KILL_BITS)
           + [HELD, GRENADES] + [w for i in range(4) for w in weapon_specs(i) + magazine_specs(i)] + RIDE_READS + RIDE_ROOM + [POOL, VEHICLE_TYPES, MACHINE_TYPES, BLADE_TYPE]
           + [VITALITY, STRUCTURE] + [global_spec(n) for n in sorted(GLOBALS)]
           + [FLAGS[k] for k in sorted(FLAGS)] + ["g_scenario->0x1e0", SWITCHES]
           + [switch_spec(i) for i in range(SWITCH_RECORDS)] + [DIFFICULTY, CHECKPOINT] + LOOK_READS + [GAME_STATE, SCENE] + MENU_READS + list(FILM_READS)
           + [w for n in DEVICES_WATCHED for w in device_specs(n)] + second.READS
           + [TEAM] + [w for i in range(ACTORS_WATCHED) for w in actor_specs(i)]
           + [w for i in range(ACTORS_WATCHED) for w in sight_specs(i)])

QUICK, FAR = 400, 14.0      # a life this short, and how far a fight goes after some of them in a row (Driver.early)
PULL, PULL_ON = 12, 5       # ticks from pull to pull of the trigger of a weapon that fires once a pull, and of each
DODGE = 16               # the ticks of a fight's step to the side
SPEED = 0.066            # a free walk's distance a tick at full deflection
WATCHED_SCRIPTS = (334, 337, 338, 341, 344, 346, 349, 366, 369, 373, 376, 387)
# the fourth level's, its sections' own scripts, each woken by the one before (they set the globals of
# TOLD4), and those of its first waves
WATCHED_SCRIPTS4 = (404, 405, 402, 399, 377, 374, 372, 362, 342, 330, 312, 297, 287, 266, 245, 230, 201, 196, 178)
# the next level's waits, in script 337's order (after volume 8 it waits for the structure's index to equal
# 2, which the game's players' update sets for a unit inside structure switch record 0's volume: volume 0),
# with script 338's between: after volume 8 (or 9) it waits for volume 9, then volume 10, and only then
# powers device 417 and waits for the structure; then after the switch (script 387 lets device
# 418, a machine on the east side of volume 0's north end, work, and wakes scripts 341 and 344) script
# 341's later wait, volume 45 east of that machine, script 344's first, volume 16, and script 387's own:
# the structure 0 again (structure switch record 1: volume 2 in structure 2) and then structure 3 (record
# 2: volume 4). Between those two the scripts woken at structure 0 wait in turn: script 346
# for volume 43 (the floor past volume 2; it then sets global 24) and volume 42 (a landing 1.0 above that
# floor), speaks its lines and unlocks devices 445 and 446; script 349 for volume 17 (2.5 above the floor),
# volume 41, then a squad's strength or volume 40, volume 39, a group's count or volume 18, volume 18, and
# the structure 3; script 366 for volume 18, volume 24, a group's count or volume 19, that count at 0,
# volume 20 and volume 35; script 369 for volume 32 (it then shuts device 440 behind the player and opens
# device 439), volume 34 and a squad's strength or volume 35. By their places the way runs 18, 24, 19, 20,
# 32, 34, 35 and then volume 4
# In structure 3 (from the scripts' bodies): script 373 waits for volume 29, then for a group of its
# squads to be down to 0.35 of its strength, and opens device 424, the door before volume 21; script 376 waits for
# the player in volume 21, shuts that door, opens 425 on the other side with a blast, and waits for volume 31, for
# the player within 4 of device 427, and for volume 26, a lift's floor (device 410), which then goes down; script
# 387's last part, script 380, waits for volume 22 round the lift's lower end and places the level's last group:
# when that is down the level is over. (Volume 48, below the way to 21, is one that kills: no goal)
# Volume 15 is script 341's first wait: a box inside volume 0's, 0.2 to 0.4 smaller on each
# side. Three of the runs stood in volume 0 outside it (0.2 to 0.7 south of its edge): script 341
# never began its waves, and its wait for one volume read as its later wait for volume 16. So the unit now
# walks on into volume 15 and stands there until script 341 has left that wait.
GOALS = (27, 28, "device", 12, 13, 7, 8, 9, 10, 0, 15, 45, 16, 46, 2, 43, 42, 17, 41, 40, 39, 18, 24, 19, 20,
         32, 34, 35, 4, 29, 21, 31, 26, 22, "last", "end")
DWELL = {27: 120, 28: 30, 12: 90, 13: 12, 7: 30, 8: 30, 9: 5, 10: 5, 0: 300, 15: 5, 45: 5, 16: 5, 46: 5, 2: 5,
         43: 5, 42: 5, 17: 5, 41: 5, 40: 5, 39: 5, 18: 5, 24: 5, 19: 5, 20: 5, 32: 5, 34: 5, 35: 5, 4: 5, 29: 5,
         21: 60, 31: 5, 26: 300, 22: 5}
# the volumes of that level in which its scripts wait for all players, not for one (scripts 365, 369, 372, 373, 376 and 380; 22 lies under
# the lift of 26, which does not go down before), and of the levels after it, by their goals' numbers: in a campaign for two the first
# one stands there until the second is in as well (Driver.both). The fifth level has none
FOR_BOTH = (21, 22, 23, 24, 26, 32, 1087, 3005, 3006, 4014, 4017, 4021, 4022, 4119) + tuple(n for lv in later.LEVELS.values() for n in lv.get("both", ()))
BOTH_FOR, BOTH_MOST = 45, 1800      # ticks both have to be in, as long as a script may take to look twice, and the ticks it is waited for
# The ways found before, as places of the next level's start frame (x
# forward, y left from the play's start) to push at in turn: a push that arrives within 0.45 takes the next,
# three pushes in a row that move under 0.3 give the way up for the search.
HINTS = {
    12: [(12.9, 9.0), (15.8, 9.0), (15.8, 9.85), (19.2, 9.85)],
    13: [(22.4, 4.6), (23.35, 1.5), (23.2, 0.05), (23.86, 0.15), (24.97, 2.33), (26.2, 0.7), (27.25, 0.2)],
    # (the last four places are on the stair, which climbs south along x 18.5 from the floor 4.0 below the
    # start and turns back north to the landing 2.0 below it: their heights send a unit
    # that walked them on the floor beside the stair back to the way's nearest floor place; runs
    # walked the whole way at the floor's height and then searched under the box. The
    # place at (17.35, -0.82) is the west side of the stair's half-way landing: from the landing's east
    # side, 18.6 or more, a straight push at the next place went back down the first flight. The first
    # flight's west edge is at x 18.0: with these places at x 18.3 a run came to 18.05 and
    # fell off it twice)
    7: [(26.9, -2.6), (24.0, -2.9), (21.5, -3.4), (19.9, -2.9), (18.4, -2.6), (18.4, 0.1), (17.3, 0.5),
        (17.3, 2.2), (18.5, 3.4), (18.5, 1.4, -3.57), (18.5, -0.85, -3.0), (17.35, -0.82, -3.0),
        (17.2, 0.9, -2.4), (17.0, 2.1, -2.0)],
    # from volume 8 down to the low room (a way of port/winplay, which runs into volume 9's box from
    # (16.9, -4.36): a straight walk at volume 9's middle meets a wall. Its place at (14.30, -2.70) stood at
    # a corner: runs that came to (14.33, -2.70) pushed at it for 300 to 500 ticks, those
    # 0.05 to 0.2 farther south walked by; the two places since are on their line. The walk up there is 2.5
    # below the start, the room beside it 3.8: a run fell off, so the places above it have their height)
    9: [(9.20, 0.04), (11.62, -1.28, -2.54), (12.60, -1.85, -2.54), (13.90, -2.72, -2.54),
        (14.80, -3.20, -2.50), (16.90, -4.36), (17.40, -6.20)],
    # from the low room's north end (where a straight walk from volume 8 stops, (17.38, -6.20)) south along
    # its floor into volume 10 (a run's, and one of port/winplay's). It begins at the ramp's foot:
    # a wall at y -5.58 stops a straight walk south from there at x 16.0 to 16.8, where
    # runs stood 200 to 700 ticks; the gap is at x 17.2)
    10: [(16.90, -4.36), (17.40, -6.20), (17.10, -7.90), (18.10, -9.00), (17.95, -10.15), (16.80, -10.50),
         (16.80, -12.06), (16.40, -13.30)],
    # from volume 10 round the south end and east into the room that holds volume 0 (a run's
    # search), then east along its south side and north along x 25 into the box (a run, the
    # first in: north of (23.1, -16.2) a push moves nothing)
    # (it begins with the low room's own places, volume 10's way, so that a unit put back
    # in the room's north end by a retreat takes the way up at a place it can walk to)
    0: [(17.10, -7.90), (18.10, -9.00), (17.95, -10.15), (16.80, -10.50), (16.80, -12.06), (16.40, -13.30),
        (16.0, -14.8), (15.97, -16.11), (16.94, -16.33), (17.76, -17.21), (19.28, -17.04), (20.49, -17.40),
        (22.35, -17.40), (23.05, -17.65), (25.00, -17.63), (25.00, -16.26), (25.00, -14.93), (25.00, -13.47)],
    # from volume 0 up a ramp south along x 24 (from the floor, 4.0 below the start, to a walk 3.0 below it
    # over the floor), east, up a second ramp north along x 25.7 to a landing 2.0 below the start beside
    # device 418, the door there (it opens while the unit stands beside it, in about 30 ticks), and east
    # through it and on east to volume 45's west end (a run, the first through; past the door
    # the floor falls to 4.2 below the start); a third number is the place's height, which the unit's must
    # be within 0.6 of (the landing and the walks are over the room's floor)
    45: [(23.83, -10.48, -4.0), (24.00, -11.28, -3.78), (24.27, -12.49, -3.16), (25.02, -12.53, -3.06),
         (25.38, -13.12, -3.0), (25.77, -11.73, -2.39), (25.58, -10.87, -2.0), (26.62, -9.96, -2.0),
         (28.35, -9.92), (30.51, -9.06), (33.01, -8.61), (34.45, -8.15), (35.70, -9.15), (37.20, -9.17)],
    # from volume 45's west end south along x 38, west through a dip in the floor, on west along y -23.6,
    # south at x 28.5 and back east along y -28.4 into the box (searches that
    # took 320 to 480 seconds each)
    16: [(38.4, -17.0), (38.0, -20.8), (35.2, -21.1), (34.5, -22.0), (34.3, -23.4), (33.2, -23.67),
         (31.7, -24.0), (30.0, -23.6), (28.4, -23.55), (28.5, -25.4), (29.3, -25.6), (29.2, -28.4),
         (30.6, -28.3), (32.1, -28.5), (33.6, -28.5), (34.6, -28.4)],
    # from volume 16 east round a wall (a straight walk ends at (36.09, -29.41)) and south into volume 46's
    # room, where script 344's waves come: the line four of the searches found, each in 1,000 to
    # 2,000 ticks
    46: [(33.6, -28.5), (34.6, -28.4), (35.45, -27.75), (37.25, -27.4), (38.1, -28.35), (38.9, -29.0),
         (39.85, -29.3), (40.3, -30.75), (40.8, -32.0), (41.15, -33.5), (41.25, -35.0), (41.65, -36.4),
         (43.0, -37.6), (43.85, -37.8), (44.15, -39.55), (44.5, -39.9), (44.8, -41.15), (45.05, -42.45)],
    # from volume 46's room west, down to a floor 6.5 below the start, through device 416, the door at
    # (32.62, -39.02) that script 344 unlocks after its last wave and spoken lines, and west along y -39 into
    # volume 2 (a run's search, the first in: the structure's index 2 to 0). The ramp down
    # begins at (38.52, -37.73) and is reached from the east along y -37.7 only: a run came to
    # the sunken walk south of it, at (39.6, -41.1), and pushed at a wall there, so the way begins
    # with that walk's places and the room's east side, north to y -37.7; the ramp's and the
    # lower floor's places have their heights, for the room's floor goes on over the door (three more down the ramp
    # (where one run walked: another went along the ledge north of it, 0.3 to the side of a straight
    # push, to over the door, and round the whole room again, twice)
    2: [(36.9, -42.3), (38.75, -42.1), (41.1, -42.9), (43.4, -42.4), (44.7, -41.3), (44.5, -39.8),
        (43.9, -39.5), (43.8, -37.7), (38.52, -37.73, -4.3), (36.4, -38.0, -4.65),
        (35.2, -38.25, -5.25), (34.3, -38.5, -5.65), (33.06, -38.65, -6.3), (32.45, -38.88, -6.5),
        (30.51, -38.96, -6.5), (29.13, -39.27, -6.5), (27.81, -39.56, -6.5), (26.36, -39.88, -6.5),
        (24.97, -40.19, -6.5)],
    # from volume 2's switch west along y -41.9, the line the first enemy placed there comes along (a run's
    # reads of it), into volume 43's east side
    43: [(22.9, -41.8, -6.5), (21.3, -41.9, -6.5)],
    # on west up the landing's east edge (that enemy is placed on it, at (20.0, -41.9), 6.2 below the start,
    # and stood at 6.0 at x 19.6; the second goes up the same edge at y -47.6, to 5.5 at x 19.8)
    # (its foot is at (20.9, -41.8): a unit stood at (20.6, -41.95), 0.35 beside it)
    42: [(20.9, -41.8, -6.5), (19.6, -42.0, -6.0), (18.3, -42.6, -5.5)],
    # along the landing's east side (a wall under volume 17's floor: a run pushed at it, at (18.45,
    # -43.35), for 400 ticks) to its south end, round the foot of the stair there and up it to the west (a run
    # walked it to its top, at (15.61, -49.56), and then off the floor's edge on the straight line to the volume);
    # from there by the places the other units stood at on that floor, 4.0 below the start (round the corner of the
    # wall at (16.5, -47.5) on its west and north sides: it held walks)
    17: [(18.3, -42.6), (18.35, -43.6), (18.4, -44.6), (18.6, -45.9), (18.6, -47.3), (19.6, -48.0), (19.3, -48.8),
         (17.2, -49.3, -4.5), (15.9, -49.4, -4.0), (16.0, -47.7, -4.0), (16.7, -46.95, -4.0), (17.8, -46.6, -4.0),
         (18.9, -46.2, -4.0), (19.8, -45.3, -4.0)],
    # round the stair's foot and up it onto the same floor (its enemies push the unit off its edge), through volume 17
    # and east out of it, south along x 23.3 and into the volume's east side, all on that floor (a run, its
    # second time; its first went farther east, up a low step at (27.0, -46.0) that held a run for hundreds of
    # ticks; the volume's own floor, 0.7 higher, has a ledge on this side)
    41: [(18.4, -44.6, -5.4), (18.6, -45.9, -5.4), (18.6, -47.3, -5.5), (19.6, -48.0, -5.5), (19.3, -48.8, -5.5),
         (17.2, -49.3, -4.5), (15.9, -49.4, -4.0), (16.0, -47.7, -4.0), (16.7, -46.95, -4.0), (17.8, -46.6, -4.0),
         (18.9, -46.2, -4.0), (19.8, -45.1, -4.0), (21.1, -44.52, -4.0), (21.9, -44.52, -4.0), (23.5, -45.4, -4.0),
         (23.5, -46.7, -4.0),
         (23.25, -47.9, -4.0), (23.25, -50.0, -4.0), (23.3, -51.3, -4.0), (24.2, -52.2, -4.0), (25.7, -54.2, -4.0),
         (26.4, -55.8, -4.0)],
    # from the volume's north side over its floor, 4.0 below the start, and east (a run, the first there)
    40: [(24.2, -52.3, -4.0), (25.7, -54.2, -4.0), (27.0, -57.1, -4.0), (28.6, -57.6, -4.0), (30.0, -58.1, -4.0),
         (31.0, -58.7, -4.0)],
    # to the platform the volume is on, 1.5 over volume 40's floor: an open stair goes down from its east side, north
    # along x 31.4, and ends at a landing 1.0 over the floor, which a jump from its north side reaches (a run, the
    # first there: one of the units from up there had come down to that landing, and stood)
    # (the landing goes from x 31.0 to 32.3 and from y -59.7 south, by the level's collision mesh; the way before round
    # 407 jumped at its west corner. Of 11 tries there the four from y -58.6, 1.2 before the edge, came up once and
    # were over it twice more, cut off in the air by a fight and by the next push; the seven from farther came down
    # under it: hence this place, as far from the edge at the landing's middle, come to within 0.15)
    # (a run made ten tries: from x 31.73 to 31.84 two of three came up, from 31.48 to 31.70 none of seven,
    # all of them stopped at the edge and slid along it to x 31.2: something stands on the landing's west part that the
    # mesh does not have. It held the unit at (31.8, -61.0) as well, on its way west to the stair's foot, both times it
    # was up: hence the jump at x 31.9, and north round that place)
    39: [(29.8, -57.8, -4.0), (31.9, -58.5, -4.0), (31.9, -60.4, -3.05, "jump"), (31.5, -60.15, -3.0),
         (31.2, -60.8, -2.95), (31.2, -61.2, -2.75),
         (31.3, -61.9, -2.4), (31.4, -62.6, -2.07), (31.0, -63.5, -2.04), (29.4, -63.5, -2.04),
         (28.7, -62.8, -2.3), (28.0, -62.0, -2.5)],
    # the ways on from there are a run's walk, the first to volume 4:
    # west over the platform and up again into the volume
    # (from volume 39's east end first west along y -63.5: straight at the third place a rail holds the unit at x 30.6)
    18: [(31.0, -63.5, -2.04), (29.4, -63.5, -2.04), (28.7, -62.8, -2.3), (28.0, -62.0, -2.5), (25.0, -61.9, -2.54),
         (25.3, -64.0, -2.06), (20.6, -66.9, -2.04)],
    # round the wall south of volume 18 on its west side and over something 0.9 high
    24: [(20.0, -67.1, -2.04), (19.6, -66.65, -2.04), (17.85, -66.95, -2.04), (17.85, -67.6, -2.04),
         (18.5, -68.5, -1.15, "jump"), (19.3, -68.75, -2.04)],
    19: [(19.3, -68.75, -2.04), (22.3, -68.75, -2.04), (27.0, -68.4, -2.04)],
    20: [(27.9, -68.7, -2.04), (29.5, -70.6, -2.04), (32.3, -66.8, -2.04)],
    # past the end of a wall at (38.8, -66.6)
    32: [(34.7, -67.1, -2.04), (37.1, -65.3, -2.04), (39.2, -66.0, -2.04), (41.05, -65.75, -2.04),
         (41.2, -67.0, -2.04), (41.6, -68.4, -2.04), (40.9, -69.4, -2.04), (41.05, -70.7, -2.04)],
    34: [(41.05, -70.7, -2.04), (41.8, -71.5, -1.99), (43.05, -73.4, -1.99), (44.5, -74.45, -1.99),
         (46.25, -75.6, -1.99), (47.95, -76.7, -1.99), (48.8, -78.1, -2.04)],
    # out of the lock's outer door, off the edge there and back north under the lock (not by the lock's own
    # corridor, which the box covers too: the way out is the way to volume 4)
    # (by the door's middle: the way by its side, over (49.8, -80.5), is barred by a rail at times; the
    # jump over that carried a run 1.7 on, and the lower floor's edge is 0.5 behind that place: three falls, and
    # a run had fallen there twice)
    35: [(48.8, -78.1, -2.04), (49.9, -79.0, -2.04), (50.9, -79.8, -4.04), (50.1, -79.3, -4.1), (49.2, -78.7, -4.2),
         (47.1, -76.0, -4.4), (46.6, -70.7, -4.4), (45.1, -69.5, -4.1), (42.5, -69.85, -4.04), (40.4, -69.85, -4.04)],
    4: [(49.8, -80.5, -4.04), (49.45, -79.5, -4.1), (49.2, -78.7, -4.2), (47.1, -76.0, -4.4), (46.6, -70.7, -4.4),
        (45.1, -69.5, -4.1), (42.5, -69.85, -4.04), (40.4, -69.85, -4.04), (38.6, -69.7, -4.04), (36.4, -69.4, -4.04),
        (33.7, -70.1, -4.04), (32.35, -70.4, -4.04), (30.8, -71.8, -4.04), (28.5, -72.9, -4.04), (24.5, -72.9, -4.04),
        (23.4, -75.4, -4.04), (23.3, -78.0, -4.04), (21.2, -77.3, -4.04), (19.7, -77.6, -4.04),
        (19.65, -79.4, -4.04), (20.6, -80.0, -4.04)],
    # west round the wall north of the door, by the south
    29: [(20.6, -80.6, -4.04), (19.0, -81.6, -4.04), (18.2, -82.2, -4.04), (16.9, -81.65, -4.04),
         (15.6, -81.2, -4.04)],
    # down through the box of volume 23 to the floor 13.0 below the start, and over it to the door (device 424)
    21: [(15.1, -82.1, -4.04), (13.4, -82.4, -4.04), (12.0, -81.1, -4.04), (11.1, -80.6, -4.04),
         (8.9, -77.8, -6.8), (5.6, -74.0, -11.6), (1.6, -70.0, -12.6), (-3.0, -67.2, -13.05),
         (-5.6, -67.6, -13.04), (-7.7, -67.1, -13.04)],
    # out of its other side (device 425) onto a floor 0.4 lower and over an arm of the big gun in the hall's middle
    # (device 412: part of its own shape, 10 wide and 24 long, from this platform up to the one round the gun; planned
    # over the level's collision mesh with that shape added)
    31: [(-7.7, -67.1, -13.04), (-8.7, -66.6, -13.04), (-9.65, -65.8, -13.04), (-10.6, -65.1, -13.4),
         (-12.7, -65.3, -13.44), (-13.8, -64.25, -13.44), (-15.5, -63.4, -13.44), (-16.7, -63.6),
         (-20.0, -61.7), (-23.5, -59.5), (-27.0, -57.5)],
    # on over the arm to that platform, down to the floor 12.0 below the start, and through the door (device 427, which
    # opens for a unit once one has been within 4 of it) onto the lift. (The arm moves: a unit at one place of it reads
    # heights up to 4 apart, so its places have none. Under the platform's edge x -35.5 is too near its wall: a run
    # was held there and came off south, down to a floor 20.0 below the start with no way up)
    26: [(-16.7, -63.6), (-20.0, -61.7), (-23.5, -59.5), (-27.0, -57.5),
         (-30.8, -54.6), (-34.4, -52.05, -10.14), (-36.2, -52.25, -12.04), (-38.2, -53.0, -12.04),
         (-41.0, -53.8, -12.04), (-42.6, -56.2, -12.04)],
    # at the lift's lower end: out through its door into the hall where the last group is placed
    "last": [(-42.6, -56.2, -27.04), (-41.0, -53.8, -27.04), (-38.0, -49.1, -27.04)],
}
# Other ways onto a known way: for a goal, (places, the index of the known way's place they lead to). The
# walk takes up whichever line has the place nearest the unit. Volume 2's: from the save script
# 344 makes north of the room, where runs were put back nine times: from (42.4, -28.4)
# the straight line at the way's place (43.8, -37.7) meets a wall at (41.4, -28.9), one step west passes it
# and the room's own south end, where the last wave often ends (a run, at (42.7, -45.9)): north by
# the line two runs left it on
LEADS = {2: [([(42.3, -28.5), (41.4, -28.9), (39.9, -29.3), (41.95, -32.9), (43.6, -35.8)], 7),
             ([(45.4, -47.2), (43.4, -44.7), (43.3, -42.3)], 4)],
         # volume 41's: from the south end of volume 17's floor, a dead end 0.7 north of the volume's own
         # edge behind a wall (two runs searched it for 4,000 ticks), north again to volume 17
         41: [([(15.9, -52.4, -4.0), (17.5, -52.7, -4.0), (19.5, -51.8, -4.0), (20.0, -50.7, -4.0),
                (19.05, -48.85, -4.0), (18.95, -47.6, -4.0)], 10),
              ([(22.2, -46.8, -6.5), (22.9, -46.1, -6.6), (22.5, -43.5, -7.0), (21.9, -42.2, -6.5),
                (20.9, -41.8, -6.5), (19.6, -42.0, -6.0), (18.3, -42.6, -5.5)], 0)],
         # volume 40's: from the room before volume 41, where a unit goes back for a weapon
         40: [([(23.5, -45.4, -4.0), (23.5, -46.7, -4.0), (23.25, -47.9, -4.0), (23.25, -50.0, -4.0),
                (23.3, -51.3, -4.0)], 0)],
         # volume 17's: from the low floor east of the landing, where its enemies drive the unit, back up volume 42's
         # slope (planned with ways.py: straight west to the stair's foot a placed thing 2.5 across stands
         # in the way at (21.7, -47.5), and held two runs at (21.75, -47.05))
         17: [([(22.2, -46.8, -6.5), (22.9, -46.1, -6.6), (22.5, -43.5, -7.0), (21.9, -42.2, -6.5),
                (20.9, -41.8, -6.5), (19.6, -42.0, -6.0), (18.3, -42.6, -5.5)], 1)],
         # off the deck of the big machine beside the ramp to volume 21, 4.01 below the start and over the ramp's lower
         # half: fights end up there, and it leads back to the ramp's head as a run came
         21: [([(4.2, -73.4, -4.0), (5.8, -73.9, -4.0), (7.6, -73.9, -4.0), (9.6, -73.6, -4.0), (10.6, -76.7, -4.0),
                (10.7, -78.7, -4.0)], 3)]}
# (and for volume 40 from both rows of racks in volume 17's room, out by its doorway: a run had gone back
# there twice in a row, the second way back ended in the room, and it pushed at the room's wall for 8,000 ticks)
_OUT_17 = [(19.7, -45.0, -4.0), (21.1, -44.52, -4.0), (21.9, -44.52, -4.0)] + LEADS[40][0][0]
LEADS[40] += [([(19.6, -50.6, -4.0), (19.5, -49.65, -4.0), (19.4, -48.65, -4.0), (19.2, -48.0, -4.0), (18.7, -46.4, -4.0)] +
               _OUT_17, 0),
              ([(18.3, -40.6, -4.0), (18.5, -41.5, -4.0), (18.58, -42.7, -4.0), (18.15, -42.85, -4.0), (18.05, -43.75, -4.0)] +
               _OUT_17, 0),
              ([(15.6, -41.15, -4.0), (16.7, -41.45, -4.0), (18.05, -43.75, -4.0)] + _OUT_17, 0)]
# and from the floor under volume 39's platform back to the jump up to it, for the goals on it (a run fell
# off beside volume 39 with volume 18 its goal, whose way begins up there, and searched the floor below it for 8,000
# ticks)
UP_39 = HINTS[39][:8]
for _goal, _way in ((18, []), (24, HINTS[18]), (19, HINTS[18] + HINTS[24]), (20, HINTS[18] + HINTS[24] + HINTS[19])):
    LEADS[_goal] = [(UP_39 + _way, 0)]
# ways to places out of the enemies' sight on a floor where the trail has none, each with the box
# (x0, x1, y0, y1) from which the walk to its first place is straight: volume 17's floor, where a checkpoint is written
# in a doorway open to its room, so a run set back there has no trail behind it. By the level's collision mesh, 0.45
# over the floor at both ends, the places that floor's enemies stood at in the first 1,000 ticks after a set back
# (2,916 readings of four runs) see 22 in a hundred of the doorway, 3 or fewer of the corner behind it and of the one
# beside volume 17's south wall. (A place's own surroundings have to be free: one inside a pillar is seen from nowhere)
# From the room's near half too it is back out to the corner behind the doorway, by (22.0, -44.7): a loose thing 1.5
# across lies before the doorway at (21.0, -45.4), not in the mesh, and held a run when it came from y -46.7. Of its
# retreats to that corner from the room the two that came round the thing were there in 200 ticks and had a full shield
# 60 later; of seven to the corner in the room, with the enemies coming after it, five were its end
# (the way in by the doorway, past the thing on its north side, where a run's walks through it went)
DOOR_17 = ((21.9, -44.52, -4.0), (21.1, -44.52, -4.0), (19.7, -45.0, -4.0))
COVER_17 = ((((19.7, -45.2, -4.0), (17.75, -43.2, -4.0)), (17.0, 21.2, -47.2, -44.3)),
            (DOOR_17 + ((17.75, -43.2, -4.0),), (21.2, 25.0, -47.4, -43.9)),
            (((22.3, -47.9, -4.0), (21.75, -48.7, -4.0)), (21.2, 25.0, -48.9, -47.4)),
            (((21.75, -48.7, -4.0),), (21.3, 24.5, -50.6, -48.9)),
            (((22.3, -50.7, -4.0), (21.75, -48.7, -4.0)), (20.0, 24.5, -53.0, -50.6)),
            # (from before the doorway back down the stair to the landing under that floor: script 346's two hold
            # the doorway, and a run stood there with no shield for 250 ticks)
            (((15.9, -49.35, -4.0), (17.2, -49.3, -4.5), (19.3, -48.8, -5.5), (18.7, -47.1, -5.5)),
             (15.0, 17.0, -49.7, -46.4)),
            (((17.2, -49.3, -4.5), (19.3, -48.8, -5.5), (18.7, -47.1, -5.5)), (16.6, 19.6, -50.0, -48.6, -5.4, -4.2)))
# before volume 18, on volume 39's platform: down the stair it came up by, seen from none of the 42 places the
# platform's enemies stood at in a run, whose shield went from 0.5 to nothing at the stair's head
COVER_39 = ((((31.5, -63.3, -2.0), (31.45, -62.4, -2.2), (31.4, -61.0, -2.9)), (30.2, 32.7, -64.4, -62.9)),
            (((29.5, -63.6, -2.0), (31.5, -63.3, -2.0), (31.45, -62.4, -2.2), (31.4, -61.0, -2.9)),
             (28.3, 30.2, -64.4, -62.5)))
# before volume 21: up the ramp and round the corner at its head. Of the 139 places where the group stood that comes
# with
# the opened door, all see the ramp's head up to x 11.5, and 4 in a hundred see the hall from x 12.5 on; a run
# went back to (10.8, -77.2) and was shot there from 8.9 away. (With the box's own heights, for the ramp)
COVER_21 = ((((11.1, -80.6, -4.0), (13.2, -81.9, -4.0)), (3.5, 12.6, -83.2, -70.5, -12.8, -3.4)),)
# before volume 31: the south corner of volume 21's room, beside the door that opens with a blast. The places where the
# hall's group stood (91) see 11 in a hundred of it, and 80 to 91 of the rest of the room and of the
# platform before it; the game writes a checkpoint in the middle of that room, and both runs were shot there
COVER_31 = ((((-8.0, -67.6, -13.0), (-8.3, -68.3, -13.0)), (-9.2, -6.0, -69.0, -65.6)),
            (((-9.3, -66.2, -13.0), (-8.0, -67.4, -13.0), (-8.3, -68.3, -13.0)),
             (-15.6, -9.2, -66.6, -62.6, -13.9, -12.6)))
# against the level's last group: the pocket on the west side of the hall's near end, seen from none of the 56 places
# where two runs read that group; what lies before it is seen by 50 to 75 in a hundred
# (0.5 lower; a corner at (-40, -49.4) keeps the unit from it on the straight way from the north: its row first)
COVER_LAST = ((((-39.4, -50.5, -27.0), (-40.4, -50.0, -27.0), (-41.7, -49.6, -27.5)), (-41.0, -34.0, -51.6, -43.0)),
              (((-41.5, -53.2, -27.0), (-43.0, -52.4, -27.5)), (-42.4, -38.4, -55.2, -51.6)))
# before volume 43: from the floor past volume 2, and from the lower one in its middle, back east through the passage the
# unit came by, 7 from where squad 60's two come down on it, so that they come at it one after the other from one side
# (two runs lost five lives between the two)
COVER_43 = ((((25.3, -41.2, -6.5), (31.2, -39.4, -6.5)), (21.0, 29.5, -42.5, -38.8)),
            (((25.35, -42.7, -7.0), (25.3, -41.2, -6.5), (31.2, -39.4, -6.5)), (22.0, 27.0, -47.5, -42.5, -7.4, -6.3)))
# the seventh level's hall under the ledge: behind the wall at its north end, from its west and its east side (YARD7; a run, on its
# way there with 0.21 of its shield, turned back toward the ledge it had come off)
COVER_YARD7 = tuple((tuple((side * x, y, 18.43) for x, y in way) + ((0.0, 67.0, 18.43),), (min(side * 0.6, side * 6.5), max(
    side * 0.6, side * 6.5), y0, y1)) for side in (-1, 1) for way, y0, y1 in (
        (((3.1, 61.0), (3.3, 63.7), (1.6, 66.5)), 47.0, 62.5), (((3.0, 65.0), (1.6, 66.5)), 62.5, 67.6)))
# (the room between its two south doors, beside the passage to the core: the corners on either side of the door, which none of
# the squads placed in the passage and before the core sees; the doorway itself all of them see, and two lives went there)
COVER_DOOR7 = ((((2.0, 38.7, 18.43),), (-0.9, 2.9, 37.3, 39.6)), (((-2.0, 38.9, 18.43),), (-2.9, -0.9, 37.3, 42.0)),
               (((0.1, 37.0, 18.43), (0.9, 38.1, 18.43), (2.0, 38.7, 18.43)), (-2.9, 2.9, 29.0, 37.3)))
COVER = {"yard7": COVER_YARD7, "door7": COVER_DOOR7, 4024: COVER_DOOR7, 4026: COVER_DOOR7, 4022: COVER_YARD7, 43: COVER_43, 17: COVER_17, 41: COVER_17, 39: COVER_39, 18: COVER_39, 21: COVER_21, 31: COVER_31, "last": COVER_LAST}
# ways to where a level's own weapons stand, each with the box from which its first place is straight, as
# COVER's: two rows of four placed racks before volume 17's floor (script objects 451 to 458), on both sides of the way
# in. A run, both its weapons dry, came by one with 240 rounds from the first place and later one with 220 from the
# second. Out of the room only the first is to be had (a wall is before the other)
RACK_17 = ((18.05, -43.75, -4.0), (18.15, -42.85, -4.0), (18.58, -42.7, -4.0))
# (all of both rows, planned with ways.py on the structure's mesh: a full rack gives up to 240 rounds and each
# lies empty after it, and nothing else is kept between here and volume 39. A run, the first to volume 40 with no life
# lost, had come there with none: its two places had both been gone to. From volume 41's floor and 40's back to them too)
# (and one of the level's two at the room's west end)
WEST_17 = ((18.05, -43.75, -4.0), (16.7, -41.45, -4.0), (15.6, -41.15, -4.0))
ROWS_17 = (RACK_17, RACK_17 + ((18.5, -41.5, -4.0),), RACK_17 + ((18.5, -41.5, -4.0), (18.3, -40.6, -4.0)), WEST_17)
ROWS_17S = (((18.7, -46.4, -4.0), (19.2, -48.0, -4.0), (19.7, -48.6, -4.0)),
            ((18.7, -46.4, -4.0), (19.2, -48.0, -4.0), (19.4, -48.65, -4.0), (19.5, -49.65, -4.0)),
            ((18.7, -46.4, -4.0), (19.2, -48.0, -4.0), (19.4, -48.65, -4.0), (19.5, -49.65, -4.0), (19.6, -50.6, -4.0)))
SOUTH_41 = ((23.25, -50.0, -4.0), (23.25, -47.9, -4.0), (23.5, -46.7, -4.0), (23.5, -45.4, -4.0))
ARMS_17 = tuple((lead + row, box) for lead, box in (
    ((), (16.4, 20.3, -47.4, -40.0)),
    # (from the southern row's own side of the corner)
    (((19.2, -48.0, -4.0), (18.7, -46.4, -4.0)), (18.4, 20.4, -51.2, -47.4)),
    # (from the head of the stair round the wall's corner at (16.5, -47.5))
    (((15.9, -49.2, -4.0), (16.0, -47.7, -4.0), (16.7, -46.95, -4.0), (17.8, -46.3, -4.0)), (15.2, 17.6, -50.0, -47.4)),
    (((19.7, -45.2, -4.0),), (20.3, 21.2, -47.2, -43.9)),
    (DOOR_17, (21.2, 27.4, -47.2, -43.4)),
    (((22.3, -50.4, -4.0), (22.3, -47.9, -4.0)) + DOOR_17, (20.8, 23.0, -53.0, -47.2)),
    (((24.2, -52.3, -4.0), (23.3, -51.3, -4.0)) + SOUTH_41 + DOOR_17, (23.0, 26.4, -54.8, -47.2)),
    (((27.0, -57.1, -4.0), (25.7, -54.2, -4.0), (24.2, -52.3, -4.0), (23.3, -51.3, -4.0)) + SOUTH_41 + DOOR_17,
     (26.4, 30.4, -59.4, -54.0)),
) for row in ROWS_17 + ROWS_17S)
# the level's own weapons beside the known ways (from its placements, each line planned with ways.py; of the
# types runs took with 180 or 240 rounds). Two lie in volume 21's room, where the game writes the checkpoint before the
# hall, and others beside the lift's lower end: a run passed both with its weapons dry, and the last group
# set it back seven times
ARMS_4 = ((((20.22, -79.03, -4.0),), (19.0, 21.6, -81.4, -78.4)), (((18.89, -81.5, -4.0),), (17.3, 20.5, -82.6, -80.6)),
          (((16.74, -84.88, -4.0),), (14.8, 19.5, -83.2, -81.4)))
ARMS_31 = ((((-7.87, -67.3, -13.0),), (-9.2, -3.0, -69.0, -65.6)),
           (((-7.23, -66.29, -13.0),), (-9.2, -3.0, -69.0, -65.6)))
ARMS_LAST = ((((-41.0, -53.8, -27.0), (-41.95, -53.42, -27.0)), (-43.6, -40.0, -57.6, -52.6)),
             (((-37.39, -48.49, -27.0),), (-40.5, -35.5, -51.6, -47.0)),
             (((-40.25, -50.0, -27.0), (-42.1, -48.81, -27.5)), (-41.0, -37.0, -51.6, -48.4)))
ARMS_18 = ((((28.48, -62.72, -2.3),), (27.2, 30.2, -63.9, -61.4)),
           (((24.54, -65.18, -2.0),), (23.2, 26.2, -66.5, -63.2)),
           (((24.11, -65.86, -2.0),), (23.2, 26.2, -66.5, -63.2)))
ARMS_20 = ((((26.09, -67.59, -2.0),), (25.0, 28.5, -69.4, -66.8)),)
ARMS_32 = ((((41.56, -70.1, -2.0),), (40.2, 42.2, -71.2, -69.2)),)
# (three on the lower floor inside volume 2's door as well, and for volume 46's waves the one beside the way
# to 16 and the two at 16, where the game writes its checkpoint: a run went into those waves with 138 rounds, and
# through the door after them with none)
LOW_2 = ((25.3, -41.2, -6.5), (25.7, -42.9, -7.0), (27.5, -44.5, -6.85), (27.85, -45.45, -6.5), (28.95, -45.7, -6.5))
ARMS_2 = ((((26.47, -40.57, -6.5),), (25.0, 27.8, -41.2, -39.0)),
          (((31.46, -40.18, -6.5), (31.95, -41.91, -7.0)), (30.6, 33.0, -40.6, -38.4)),
          (((31.46, -40.18, -6.5), (32.06, -42.5, -7.0)), (30.6, 33.0, -40.6, -38.4)),
          # (one more on that floor, in its south-east corner, that no run had gone to)
          (LOW_2, (24.4, 27.8, -43.4, -39.0)))
# (the first of them is near where the retreats from volume 17's doorway end too: two runs used all they had on the
# two that hold it)
STAIR_43 = ((18.6, -47.3, -5.5), (18.6, -45.9, -5.5), (18.4, -44.6, -5.5), (18.3, -42.6, -5.5), (19.6, -42.0, -6.0),
            (20.9, -41.8, -6.5), (23.5, -41.3, -6.5))
ARMS_43 = tuple((STAIR_43 + way, (15.4, 27.8, -49.6, -39.0)) for way in (((26.47, -40.57, -6.5),), LOW_2))
ARMS_46 = ((((35.88, -28.5, -4.0),), (33.2, 36.4, -29.0, -27.4)), (((33.76, -27.85, -4.0),), (33.2, 36.4, -29.0, -27.4)))
ARMS = {45: ((((25.13, -11.02, -2.0),), (24.6, 26.4, -11.9, -10.0)),), 2: ARMS_2, 43: ARMS_2,
        16: ((((36.51, -18.5, -4.0),), (36.2, 38.7, -21.2, -17.8)),), 46: ARMS_46,
        42: ARMS_43, 17: ARMS_17 + ARMS_43, 41: ARMS_17, 40: ARMS_17, 39: ARMS_18, 18: ARMS_18, 24: ARMS_18, 19: ARMS_20, 20: ARMS_20,
        32: ARMS_32, 34: ARMS_32, 4: ARMS_4, 29: ARMS_4, 21: ARMS_4, 31: ARMS_31, "last": ARMS_LAST}
# the goals before which the unit goes there with more rounds left than arms_under: the last group took a run
# some 110 rounds and more, and there are none on the way between
ARMS_UNDER = {46: 300, 31: 250, "last": 250}
# ---- the fourth level: 132 trigger volumes. Its goals are its volumes' numbers + FOURTH, so that no rule
# of the third level's volumes is taken for one of its own; the places are from the play's start with the world's axes
FOURTH = 1000
VOLUMES4 = 132
START4 = (-592.15, -629.95, 1.57)
# "waves4": script 411's first waves are over once script 377 sees the player in volume 67, the yard, and sets global
# 43; "gate4": script 374 then waits for the gate (cutscene flag 3) within 30 degrees of the view, has it broken open
# (device 101, script object 101) and sets global 44. From there on each section's script waits for the unit in one of
# its volumes and sets its global: 15 or 16 (global 37), 18 (36), 22 or 23 (32), 28 to 30 (29), 37 (28), 41 (24), 47
# (23), 50 (20), 51 (14), 53 (13). The structure switches are volumes 0 (0 to 1) and 2 (1 to 2)
GOALS4 = tuple([1079, "waves4", "gate4"] + [FOURTH + n for n in (
    16, 17, 18, 20, 19, 23, 27, 21, 29, 34, 31, 37, 41, 0, 43, 70, 77, 48, 49, 50, 51, 88, 89, 52, 53, 2,
    55, 56, 57, 96, 58, 97, 54, 61, 60, 98, 84, 63, 69, 62, 64, 65)] + ["end4"])
TOLD4 = {1016: 37, 1018: 36, 1023: 32, 1029: 29, 1037: 28, 1041: 24, 1050: 20, 1051: 14, 1053: 13, 1084: 9, 1065: 3}
GATE4 = (21.08, 17.96, -0.79)               # cutscene flag 3, in the gate
YARD4 = (10.45, 15.2, -1.57)                # the stand between the waves: in volumes 67 and 79, not in 11 or 68
# planned ways to where the yard's enemies stand off, higher than the unit: the side room in the east by its ramp, from
# the yard and from the nook under it (a run pushed 4,000 ticks at the wall between), the west walkway, and
# the start's own floor
_ROOM4 = [(20.45, 28.65, -1.57), (24.85, 28.65, -0.43), (25.25, 29.05, -0.43), (25.25, 30.45, -0.43)]
_WALK4 = [(9.05, 27.05, -1.57), (7.45, 28.45, -1.36), (7.65, 31.05, -0.06), (9.25, 32.25, 0.13)]
HUNTS4 = ([(12.85, 20.65, -1.57)] + _ROOM4,
          [(22.05, 29.45, -1.47), (21.85, 30.25, -1.37), (21.45, 30.65, -1.37), (20.45, 30.65, -1.55),
           (19.85, 30.05, -1.57), (20.05, 29.05, -1.57)] + _ROOM4,
          _WALK4 + [(11.25, 31.05, 0.13), (12.45, 29.45, 0.13), (13.45, 29.05, 0.13), (14.25, 28.05, 0.13),
                    (10.25, 23.45, 0.13)],
          _WALK4[:3] + [(9.65, 32.45, 0.13), (10.25, 33.45, 0.13), (12.65, 33.25, 0.13), (15.65, 31.45, 0.13)],
          [(10.45, 11.45, -1.57), (10.25, 4.45, -0.36), (9.85, 4.05, -0.33), (6.65, 3.85, -0.33)],
          # (and round the wall in the north to a group that waits behind it on the yard's own floor: a run pushed at the
          # wall for 4,000 ticks and more; walked by a run, while others' came out by themselves)
          [(18.85, 27.05, -1.63), (19.25, 32.05, -1.63), (20.05, 37.45, -1.57), (20.65, 38.05, -1.57),
           (23.45, 37.65, -1.57), (24.45, 37.85, -1.57)],
          # (from the nook under the west walkway, shut to the east at x 12.3, out by the south and round to the same
          # floor: a run pushed at that wall for 800 ticks)
          [(12.05, 30.05, -1.57), (10.65, 26.05, -1.57), (10.85, 24.65, -1.57), (12.25, 24.25, -1.57), (13.85, 24.65, -1.57),
           (17.25, 29.45, -1.63), (19.25, 33.85, -1.63), (20.05, 37.45, -1.57), (20.65, 38.05, -1.57), (23.45, 37.65, -1.57),
           (24.45, 37.85, -1.57)])
# planned over the level's collision mesh with ways.py (--volumes 132, structures 0, 1 and 2)
HINTS.update({
    1079: [(9.05, 4.05, -0.32), (9.85, 4.05, -0.33), (10.45, 4.65, -0.36), (10.45, 11.45, -1.57), YARD4],
    "yard": [(9.05, 4.05, -0.32), (9.85, 4.05, -0.33), (10.45, 4.65, -0.36), (10.45, 11.45, -1.57), YARD4],
    1016: [(10.45, 16.65, -1.57), (19.45, 18.0, -1.6), (22.25, 17.65, -1.5), (27.0, 17.6, -1.5), (32.65, 17.45, -2.0)],
    1017: [(32.65, 17.45, -2.0), (33.45, 11.85, -1.57), (35.65, 11.25, -1.72), (40.05, 11.05, -2.57)],
    1018: [(40.05, 11.05, -2.57), (47.05, 11.05, -2.57), (52.85, 9.25, -1.57), (53.85, 7.65, -1.57)],
    1020: [(53.85, 7.65, -1.57), (56.45, 5.45, -1.97), (58.45, 5.45, -1.97)],
    1019: [(58.45, 5.45, -1.97), (61.05, 5.65, -1.86), (61.45, 6.05, -1.57)],
    1023: [(61.45, 6.05, -1.57), (64.65, 7.85, -1.57), (68.25, 8.05, -1.57), (68.65, 9.45, -1.6)],
    1027: [(68.65, 9.45, -1.6), (68.65, 12.25, -1.63), (68.45, 13.25, -1.61)],
    1021: [(68.45, 13.25, -1.61), (68.85, 13.85, -1.62), (69.45, 22.85, -1.57)],
    1029: [(69.45, 22.85, -1.57), (70.05, 24.85, -1.57), (75.85, 25.05, -1.59)],
    1034: [(75.85, 25.05, -1.59), (80.25, 31.85, -1.63), (81.45, 38.45, -1.57)],
    1031: [(81.45, 38.45, -1.57), (82.05, 41.45, -1.57), (82.05, 42.25, -1.57), (82.85, 43.25, -1.57)],
    1037: [(82.85, 43.25, -1.57), (83.65, 44.85, -1.47)],
    1041: [(83.65, 44.85, -1.47), (95.45, 45.05, -1.07), (106.05, 45.05, -1.07)],
    1000: [(95.45, 45.05, -1.07), (104.5, 45.0, -1.07)],
    1043: [(106.45, 45.05, -1.12), (109.85, 48.65, -1.57)],
    1070: [(109.85, 48.65, -1.57), (110.25, 52.65, -1.57), (110.85, 53.25, -3.06), (116.25, 65.05, -3.22),
           (117.85, 68.45, -3.98)],
    1077: [(117.85, 68.45, -3.98), (118.25, 73.25, -6.53), (120.65, 85.05, -6.87), (120.65, 96.85, -6.51),
           (116.85, 108.65, -6.97), (111.85, 120.45, -6.6), (111.65, 127.05, -6.9), (105.65, 133.25, -6.83)],
    1048: [(105.65, 133.25, -6.83), (93.85, 145.05, -6.21), (82.05, 156.45, -5.91), (79.65, 158.45, -5.84)],
    1049: [(79.65, 158.45, -5.84), (67.85, 158.45, -4.65), (67.45, 158.45, -4.73)],
    # (loose containers stand at x 67.2 to 71, north of y 158.8, which the level's mesh does not have: a run
    # was held in their corner; so round them by the west)
    1050: [(67.45, 157.4, -4.75), (65.9, 157.3, -4.84), (62.05, 157.45, -4.93), (62.05, 165.05, -4.54),
           (64.65, 172.65, -4.87), (64.65, 175.65, -4.87)],
    # (volume 51 is a slab 517 long and 17 deep that lies across the way here: its middle is 100 to the side)
    1051: [(64.65, 175.65, -4.87), (72.85, 181.85, -5.61), (74.45, 184.45, -5.54), (74.45, 196.25, -6.55),
           (74.45, 208.05, -6.16), (74.45, 219.85, -7.0), (78.85, 231.65, -7.69), (83.05, 236.25, -7.78)],
    # (the short stair to 88 goes up askew, 0.6 wide, a rail on its south side and nothing on its north: so up its
    # middle; a run slid off it and took 900 ticks to come up again)
    1088: [(83.05, 236.25, -7.78), (82.85, 237.05, -7.67), (75.65, 243.85, -8.11), (63.85, 243.85, -7.58),
           (60.4, 240.5, -6.62), (59.6, 240.75, -6.45), (59.05, 241.2, -5.98), (58.6, 241.6, -5.63), (58.2, 242.0, -5.27),
           (57.7, 242.25, -5.06), (57.1, 242.0, -5.02)],
    1089: [(57.1, 242.0, -5.02), (54.85, 243.85, -5.02), (54.25, 244.45, -7.09), (52.25, 246.45, -7.45),
           (42.25, 256.25, -8.21)],
    1052: [(42.25, 256.25, -8.21), (30.45, 260.65, -8.05), (20.25, 264.25, -8.25)],
    1053: [(20.25, 264.25, -8.25), (11.45, 268.25, -5.53), (6.05, 280.05, -5.44), (1.85, 291.85, -5.44),
           (-8.15, 301.45, -5.48), (-10.35, 299.85, -5.56)],
    1002: [(-10.35, 299.85, -5.56), (-19.55, 308.25, -5.44), (-24.35, 313.05, -5.44)],
    1055: [(-25.95, 318.05, -5.44), (-27.55, 329.85, -5.44), (-27.75, 341.65, -5.44), (-25.35, 348.25, -5.44)],
    1056: [(-25.35, 348.25, -5.44), (-22.75, 360.05, -5.44), (-20.95, 371.85, -5.36), (-19.35, 378.65, -5.33)],
    1057: [(-19.35, 378.65, -5.33), (-19.35, 390.45, -5.44), (-24.75, 402.25, -6.69), (-29.35, 412.45, -9.31)],
    1096: [(-29.35, 412.45, -9.31), (-29.35, 424.25, -9.44), (-30.35, 429.25, -9.49)],
    1058: [(-30.35, 429.25, -9.49), (-37.35, 437.05, -10.07), (-39.55, 442.05, -12.9), (-39.95, 453.85, -13.44),
           (-41.35, 462.25, -13.44), (-41.55, 465.25, -13.44)],
    1097: [(-41.55, 465.25, -13.44), (-40.35, 474.45, -13.44), (-36.75, 483.45, -13.44), (-30.95, 491.05, -13.44)],
    1054: [(-30.95, 491.05, -13.44), (-19.35, 502.85, -13.3), (-15.75, 506.85, -12.47)],
    1061: [(-15.75, 506.85, -12.47), (-8.35, 514.25, -9.6)],
    1060: [(-8.35, 514.25, -9.6), (3.45, 526.05, -9.44), (14.25, 537.85, -8.82), (15.25, 538.85, -9.34)],
    1098: [(15.25, 538.85, -9.34), (27.05, 550.65, -9.44), (32.45, 556.05, -9.44)],
    1063: [(32.45, 556.05, -9.44), (32.45, 564.45, -9.16), (31.85, 565.05, -8.24, "jump"), (34.05, 576.85, -8.24),
           (34.05, 588.65, -8.24), (33.25, 590.05, -8.24), (31.25, 595.25, -9.18), (31.25, 607.05, -9.44),
           (29.65, 618.85, -9.44), (24.85, 630.65, -9.44), (19.85, 642.45, -9.44), (15.65, 654.05, -9.44),
           (14.85, 662.45, -9.44), (18.05, 666.05, -9.47)],
})
# (out of the nook under the west walkway, shut to the east at x 12.3, or down from that walkway and out: a run,
# there for the yard's weapons, pushed at that wall for 1,300 ticks on its way to the gate)
_NOOK4 = [(10.65, 26.05, -1.57), (10.85, 24.45, -1.57)]
LEADS[1016] = [([(12.05, 32.05, -1.57), (12.05, 29.05, -1.57)] + _NOOK4, 0),
               ([(9.25, 32.25, 0.13), (7.65, 31.05, -0.06), (7.45, 28.45, -1.36), (9.05, 27.05, -1.57)] + _NOOK4, 0)]
# the road from the low ground beside volume 43, where friends come with one, to the level's last volume, for a vehicle
# planned over the second and third structures' meshes with 1.2 to 1.6 free on both sides, round the crates
# the level places, and round the scenery, machines and crates the meshes do not
# have: at (101.2, 138.3), (66.5, 159.7) and (64.2, 171) by volume 50, (20.7, 263.1) at 52,
# (-26.6, 412.2), (-42.7, 463.8) at 58, (28.3, 555.7) at 98, (38, 589.7) behind it (this one planned after the last run),
# (12.5, 720.2), (9.0, 913.9), (18.5, 923.3) and, on foot, the last tunnel's end
ROAD4 = (
    (101.0, -12.5, -3.4), (102.0, -6.5, -3.4), (103.0, -0.5, -3.4), (104.6, 5.5, -3.4), (107.2, 11.0, -3.5),
    (110.0, 16.5, -3.6), (112.6, 22.1, -3.6), (114.8, 27.9, -3.6), (115.6, 33.9, -3.6), (115.6, 39.9, -3.6),
    (116.4, 45.9, -3.6), (116.4, 51.9, -3.6), (115.4, 57.9, -3.3), (115.8, 63.9, -3.0), (117.8, 68.5, -4.0),
    (117.4, 74.5, -6.8), (124.0, 91.6, -6.9), (117.8, 103.5, -6.0), (114.0, 115.1, -7.4), (113.6, 127.2, -7.2),
    (109.4, 131.7, -7.0), (105.6, 133.2, -6.8), (99.4, 135.6, -6.3), (95.0, 141.0, -6.1), (91.2, 144.9, -6.2),
    (80.0, 157.5, -5.9), (76.0, 159.5, -5.3), (72.5, 159.7, -4.9), (70.2, 159.2, -4.7), (68.9, 157.4, -4.7),
    (66.6, 156.6, -4.8), (64.0, 157.3, -4.9), (61.8, 160.5, -4.8), (60.9, 165.0, -4.6), (61.0, 171.5, -4.9),
    (61.4, 174.6, -4.9), (63.8, 177.0, -4.9), (67.4, 179.5, -5.4), (73.4, 180.2, -5.8), (75.8, 185.9, -5.9),
    (75.8, 191.9, -6.3), (74.4, 196.1, -6.5), (74.4, 219.9, -7.0), (78.6, 224.5, -7.4), (79.8, 230.5, -7.8),
    (84.0, 234.9, -7.7), (81.4, 240.5, -7.1), (77.0, 244.9, -8.4), (71.4, 242.2, -7.7), (56.2, 249.9, -7.7),
    (44.8, 254.1, -7.7), (37.6, 260.5, -8.3), (30.0, 266.6, -8.0), (26.6, 267.6, -7.7), (20.6, 267.3, -8.2),
    (16.8, 266.4, -7.2), (14.6, 266.1, -6.3), (11.2, 266.1, -5.5), (9.6, 268.6, -5.4), (7.0, 272.7, -5.4),
    (4.6, 285.1, -5.4), (-0.8, 295.9, -5.4), (-4.8, 300.5, -5.4), (-13.4, 302.1, -5.4), (-18.6, 305.2, -5.4),
    (-22.8, 309.7, -5.4), (-27.8, 318.2, -5.4), (-28.8, 324.3, -5.4), (-28.6, 341.1, -5.4), (-27.0, 346.9, -5.4),
    (-23.4, 351.7, -5.4), (-23.0, 363.7, -5.4), (-18.2, 377.5, -5.4), (-17.8, 383.5, -5.4), (-18.8, 389.5, -5.4),
    (-23.8, 403.7, -7.1), (-23.6, 409.7, -8.9), (-23.6, 412.5, -9.2), (-24.6, 415.0, -9.4), (-28.0, 419.0, -9.4),
    (-32.6, 432.1, -9.6), (-38.0, 438.2, -10.8), (-40.6, 443.9, -13.2), (-41.8, 455.0, -13.4),
    (-43.6, 461.2, -13.4), (-44.9, 463.8, -13.4), (-43.0, 467.0, -13.4), (-42.4, 469.5, -13.4),
    (-42.4, 474.1, -13.4), (-35.6, 489.1, -13.4), (-19.0, 507.1, -12.9), (-16.0, 508.1, -12.3),
    (-11.8, 512.7, -10.1), (-7.4, 517.1, -9.5), (6.4, 530.5, -9.4), (9.8, 535.7, -9.4), (22.5, 547.5, -9.4),
    (30.4, 553.3, -9.4), (33.6, 558.5, -9.4), (35.8, 567.2, -9.4), (39.9, 578.1, -9.4), (40.4, 585.5, -9.4),
    (40.4, 592.3, -9.4), (38.6, 595.2, -9.4),
    (32.0, 599.1, -9.4), (28.6, 604.2, -9.4), (26.8, 616.2, -9.4), (22.2, 621.7, -9.4), (19.6, 639.7, -9.4),
    (15.2, 650.9, -9.4), (13.6, 658.1, -9.4), (13.4, 664.1, -9.4), (16.8, 669.1, -9.6), (20.6, 678.1, -9.4),
    (20.0, 702.1, -9.4), (13.6, 717.4, -9.4), (9.8, 719.8, -9.4), (9.6, 724.0, -9.4), (9.2, 728.2, -9.4),
    (8.2, 734.2, -9.4), (1.6, 751.2, -9.4), (-2.4, 756.1, -9.4), (-4.6, 761.7, -9.4), (-12.8, 772.2, -9.4),
    (-17.6, 783.5, -9.4), (-20.8, 788.7, -9.4), (-35.0, 802.7, -8.9), (-43.6, 811.7, -12.8), (-50.0, 819.1, -13.4),
    (-64.2, 830.9, -13.4), (-69.6, 833.7, -13.4), (-81.4, 836.9, -13.4), (-99.4, 837.2, -13.4),
    (-104.0, 836.1, -13.4), (-140.0, 837.7, -13.4), (-176.0, 837.7, -13.4), (-180.0, 837.1, -13.4),
    (-184.4, 841.5, -13.4), (-195.0, 847.7, -13.4), (-199.2, 852.1, -13.4), (-202.2, 857.2, -13.4),
    (-204.4, 863.1, -13.4), (-205.2, 869.1, -13.4), (-208.2, 874.7, -13.4), (-208.6, 886.7, -13.6),
    (-208.4, 898.7, -16.9), (-207.8, 916.7, -17.4), (-202.2, 930.9, -17.4), (-199.2, 936.1, -17.4),
    (-195.0, 940.5, -17.4), (-190.0, 943.9, -17.4), (-184.4, 946.2, -17.4), (-178.4, 947.5, -17.4),
    (-154.4, 947.7, -17.4), (-144.0, 946.7, -17.4), (-138.4, 944.5, -17.4), (-128.8, 937.1, -17.4),
    (-123.2, 934.9, -17.4), (-108.6, 920.7, -17.4), (-91.0, 903.1, -17.4), (-86.4, 898.9, -17.4),
    (-73.2, 885.7, -17.4), (-64.8, 880.7, -17.4), (-58.8, 879.7, -17.4), (-28.8, 878.9, -17.4),
    (-16.8, 885.1, -17.4), (-11.8, 888.9, -17.4), (10.2, 910.7, -17.4), (22.0, 921.5, -17.4), (26.6, 931.0, -17.5),
    (24.4, 934.6, -17.4), (22.9, 937.0, -17.4), (23.4, 938.9, -17.3), (25.2, 940.8, -17.3), (27.6, 942.4, -17.4),
    (30.5, 944.0, -17.4), (38.0, 948.2, -17.4), (58.0, 956.5, -17.4), (70.0, 956.2, -16.4), (106.0, 956.2, -9.5),
    (112.0, 957.1, -8.3))


# the last tunnel's end, 80 before the last volume: a big enemy vehicle (2.35 in radius) stands at (25.6, 937.7), two crates
# and a pillar beside it as far as (30.8, 938.3). Two runs were held between them, each in its own vehicle and then on foot
# behind it, for 40 to 80 s. Past this y of the start's frame the unit walks, by the free lane along the other wall
LAST_GAP = 926.0


def road_way(goal, *ends):
    """The road's places from the one nearest the first of ends to the one nearest the second, as a known way."""
    i, j = (min(range(len(ROAD4)), key=lambda k: math.dist(ROAD4[k], e)) for e in ends)
    HINTS[goal] = list(ROAD4[i:j + 1])


# volume 84's script (180) sets global 9 and wakes the last section's; script 178 waits for 63, 69, 62 and 64 in turn;
# script 412, the level's own, for volume 65 only: that is its end
road_way(1084, (27.2, 553.2, -9.4), (13.6, 658.1, -9.4))
road_way(1063, (13.6, 658.1, -9.4), (20.6, 678.1, -9.4))
road_way(1069, (20.6, 678.1, -9.4), (-4.6, 761.7, -9.4))
road_way(1062, (-4.6, 761.7, -9.4), (-154.4, 947.7, -17.4))
road_way(1064, (-154.4, 947.7, -17.4), (-28.8, 878.9, -17.4))
road_way(1065, (-28.8, 878.9, -17.4), (106.0, 956.2, -9.5))
DWELL.update(dict((g, 5) for g in GOALS4 if isinstance(g, int)))
# what the unit may drive: the level's vehicle types by number, with how far from its middle the unit stands
# to take the driver's seat: 0 has four wheels, 2 is a small one with a gun of its own. Squads 98 (two of the small ones
# at (10.5, 273.0) and (-4.2, 304.9), once volume 51 is passed), 71 and 91 come with ones nobody sits in, and scripts
# 265, 228 and 200 have friends bring one with wheels
# (the game asks, by src/unit_object_type.cpp and the level's data, that the unit's middle is within 1.25 of the
# seat's marker, that it looks at the MARKER within so many degrees, and that it stands on the side the marker points to,
# within so many degrees. Each kind's: how far from the marker to stand, the marker's place in the vehicle's own frame,
# the ways off from it to stand in, in degrees from the vehicle's own way (the small one's points backward, 110 to each
# side; the four-wheeled one's to the left, 70), and how far the view may be off, 60 and 70. Until then the driver stood
# round the middle and looked at the middle: of the presses from 0.4 to 0.8 of the small one 14 of 33 took the
# unit in, and a run pressed 6 and 7 times at two of them for nothing)
RIDES = {0: (0.85, (0.07, 0.26), (80, 45, 115, 25, 135)), 2: (0.7, (0.18, 0.0), (180, 125, -125, 95, -95, 150, -150))}
RIDE_SIZE = {0: 1.1, 1: 5.6, 2: 0.8, 3: 2.4, 4: 5.2, 6: 4.6, 7: 0.9}  # (every kind's radius: what one in the way is passed by)
RIDE_FROM = 1043
# the ridden vehicle tips over (from the traces of the drives): its upward axis under TIP
# and falling. Of their 92 dips under 0.7 65 stopped at 0.4 or above, and the unit was out of its seat after one of them;
# 27 went lower, and it was out after 12. From 0.7 to nothing takes some 10 ticks. The stick is let go meanwhile, TIP_LONG
# ticks at most, since a slope the road goes along (at (-28, 881)) holds it at 0.45 to 0.65 for 200 ticks at full speed
TIP, TIP_LOST, TIP_LONG = 0.7, 0.4, 45
# where the road goes over a lip or an edge that threw it up at full speed, 5.1 a second: the middle of the last stretch
# before it, how near that is, and what each did in those runs. There the stick is pushed SLOW_STICK of the way only
SLOW4 = ((-3.5, 298.6, 4.5),            # 0.43 to 0.61 in each of four runs
         (-36.2, 436.5, 6.0),           # the edge at (-38, 439), 2.4 down: 0.63 to 0.66, and once on its nose and over
         (13.5, 661.5, 5.0),            # 0.59, -0.66, 0.40
         (-31.5, 799.3, 5.5),           # the lip at (-34.6, 802.4), 1.0 up and 4 down: -0.99 to 0.02 in four of five passes
         (-208.6, 886.0, 6.0))          # 0.37 to 0.41 in three
SLOW_STICK = 0.5
# edges of the third level with nothing under them, each a place and how far round it no fallen weapon is gone to: the lower
# floor's before volume 35, where a run walked off for a weapon whose owner had been read in the air, falling
NO_FLOOR = ((50.4, -82.2, 2.0),)
# a unit shut in: so many ticks before one goal of the fourth level or the next within a square of so much, and it goes back to
# the game's last checkpoint by the pause screen's second item, which asks nothing (src/pause_game.cpp), if that is older than
# its time there; twice a goal. (A run spent 9,200 ticks in a pocket behind the containers before volume 50,
# open at one place only, until it was sent back so by hand.)
PEN, PEN_TICKS = 14.0, 4500
# (not for the seventh level's way up its core: a room 21 across, in which up to 23 come in waves; a run was sent back from there
# with all of them beaten)
# (nor at the foot of the seventh level's shaft: a run fought there for 4,500 ticks, had beaten the last of them, and was taken back to
# before the first, twice)
NO_PEN = (4035, 4018)
BACK_LINES = ("+1 tap start-button", "+4 tap dpad-down", "+3 tap a-button")
RIDE_BACK = 75.0                        # how much of the road it goes back for one on foot
# ---- the level after the fourth: 117 trigger volumes, in the fourth's own world, so START4's frame holds
# for it. Its goals are its volumes' numbers + FIFTH. The ways are planned with ways.py over its first two structures, and
# where a run had walked, by its own path: from volume 65 on it had searched 19,000 ticks at two steps, the
# first of which has a ramp on its west side and the second, 1.0 high, wants a jump at (845.4, 862.1)
FIFTH = 2000
VOLUMES5 = 117
GOALS5 = tuple(FIFTH + n for n in (
    3, 4, 5, 6, 7, 8, 9, 11, 10, 12, 63, 16, 87, 14, 15, 78, 79, 80, 17, 113, 114, 73, 65, 67, 71, 68, 69, 70, 72, 19, 18,
    74, 20, 108, 22, 23, 24, 25, 39, 40, 34, 38, 41, 29, 32, 30, 31, 36, 33, 61, 105, 76, 89, 66)) + (
    "platform5", "aboard5", "end5")
# the level begins with a big vehicle beside the unit that nobody sits in (its type 0: radius 2.2, a driver's door on either
# side, taken from within 1.75), and its road is wide enough for it, 1.6 free on both sides, as far as the steps past volume
# 114 (planned with the road planner over the floors, clear of scenery and crates). On foot a run lost
# its life on it before volume 9, and the game writes no checkpoint there: back to the level's first tick
RIDES5 = {0: (1.55, (-0.03, 0.0), (90, -90, 75, -75, 105, -105))}
RIDE_SIZE5 = {0: 2.2, 1: 1.1, 2: 5.6, 3: 0.8, 4: 1.7, 5: 1.4, 6: 5.2, 7: 0.8, 8: 0.4}
ROAD5 = (
    (169.0, 951.1, -5.4), (175.0, 950.4, -5.4), (181.0, 950.6, -5.4), (187.0, 951.3, -5.4), (193.0, 951.5, -5.4),
    (199.0, 951.5, -5.4), (205.0, 951.5, -5.4), (211.0, 951.5, -5.4), (217.0, 951.5, -5.4), (223.0, 951.5, -5.4),
    (228.4, 948.5, -5.4), (234.4, 948.2, -5.3), (240.4, 948.5, -5.1), (246.4, 948.9, -4.9), (252.2, 950.7, -4.5),
    (258.2, 950.7, -4.1), (264.2, 950.7, -3.6), (277.4, 949.7, -2.1), (283.4, 950.2, -1.6), (289.4, 950.2, -0.8),
    (295.4, 950.2, -0.0), (301.4, 950.2, 0.8), (309.0, 949.9, 1.9), (315.0, 949.1, 2.6), (321.0, 949.2, 3.6),
    (327.0, 949.2, 4.4), (332.0, 951.1, 5.1), (338.0, 951.1, 6.0), (344.0, 951.1, 6.8), (350.0, 951.1, 7.6),
    (356.0, 951.1, 8.4), (362.0, 951.1, 9.1), (368.0, 951.1, 9.9), (374.0, 951.1, 10.5), (377.0, 951.1, 10.9),
    (383.0, 951.1, 11.4), (389.0, 951.1, 11.9), (395.0, 949.7, 12.5), (400.6, 951.9, 12.7), (408.0, 952.5, 13.1),
    (414.0, 952.5, 13.2), (420.0, 952.5, 13.3), (426.0, 952.5, 13.3), (431.8, 953.1, 13.3), (437.8, 953.1, 13.3),
    (443.8, 953.1, 13.2), (449.8, 953.1, 12.9), (455.8, 953.1, 12.6), (461.8, 953.1, 12.2), (467.8, 953.1, 11.7),
    (473.8, 953.1, 11.2), (479.0, 951.7, 10.7), (485.0, 951.7, 10.0), (491.0, 951.7, 9.3), (497.0, 951.7, 8.6),
    (503.0, 951.7, 7.8), (509.0, 951.7, 7.0), (515.0, 951.7, 6.1), (521.0, 951.7, 5.3), (526.4, 948.9, 4.5),
    (531.9, 951.7, 3.7), (538.0, 951.9, 2.8), (544.0, 951.9, 2.0), (550.0, 951.9, 1.1), (556.0, 951.9, 0.3),
    (562.0, 951.9, -0.5), (568.0, 951.9, -1.2), (573.9, 950.1, -1.8), (579.9, 950.1, -2.5), (585.9, 950.1, -3.1),
    (591.4, 947.2, -3.7), (597.0, 946.2, -4.2), (603.0, 947.1, -4.6), (609.0, 947.1, -4.9), (615.0, 947.1, -5.2),
    (621.0, 947.1, -5.3), (627.0, 947.1, -5.4), (633.0, 947.1, -5.4), (639.0, 947.1, -5.4), (645.0, 947.1, -5.4),
    (651.0, 947.1, -5.4), (656.6, 949.7, -5.4), (659.0, 950.7, -5.4), (665.0, 950.2, -5.4), (671.0, 950.1, -5.4),
    (677.0, 950.1, -5.4), (683.0, 950.1, -5.4), (689.0, 949.1, -5.4), (694.9, 947.5, -5.4), (700.9, 947.5, -5.4),
    (706.9, 946.7, -5.4), (712.9, 946.7, -6.1), (718.9, 946.7, -7.3), (726.0, 945.2, -8.7), (732.0, 944.2, -9.8),
    (738.0, 944.2, -11.0), (744.0, 943.2, -12.1), (750.0, 943.2, -13.3), (756.0, 943.2, -14.4), (761.9, 944.9, -15.5),
    (767.6, 943.2, -16.7), (769.9, 942.2, -17.0), (774.0, 943.2, -17.4), (780.0, 942.2, -17.4), (786.0, 942.9, -17.4),
    (791.9, 941.2, -17.4), (796.2, 936.9, -17.4), (801.5, 933.7, -17.4), (805.9, 929.5, -17.4), (809.5, 924.5, -17.4),
    (813.9, 920.1, -17.4),)
RIDE_TO5 = 806.0                            # (no vehicle is gone to past here)
# past 66 the level waits for its big platform (script 257): it goes on along the street once the unit is in 61, waits for it
# in 89, and stands still at last as global 18 is set. The driver stands in the passage before the bridge until then, and
# then goes to the ledge at the bridge's far end, over that street: to its open south rim, y 637.0, where the platform's side
# is 2.4 away and 1.4 below. (A run jumped from y 638.95 twice: it came down to the deck's height 0.5 to 1.3
# short of it, and fell in the street.) A gun on a stand and three crates are along the rim; the free lane, 0.7 wide, is
# between the last of them, to x 1076.8, and the curb at the ledge's east side
WAIT5, LEDGE5 = (1022.9, 655.0, -7.17), (1077.3, 637.4, -7.17)
# on board (planned with ways.py's code over the platform's own surfaces): places of its body's frame. Its upper floor, where
# the unit may come down; the way from there down the slope in its middle to its lower floor's back end, volume 85, whose box
# this is (corner, extent); and how far from the ledge the crossing is tried
DECK5 = ((-4.6, -2.2, 3.2), (6.0, 2.2, 3.2))
DOWN5 = [(4.0, 0.0, 2.96), (2.0, 0.0, 2.96), (-0.6, 0.0, 2.96), (-1.2, 0.0, 2.88), (-2.6, 0.0, 2.04), (-4.0, 0.0, 1.2)]
# the stand at the upper floor's front, and the way there from where the unit comes down: the slope's head opens into a
# passage 0.8 wide between two walls that runs straight to it, so that whoever comes up does so one at a time, 4 to 6 off.
# (A run went down at once, among nine, and beat two before a blow took it; the time after, two of them had come
# up and stood 1.2 from where it landed. Its first time there its own shot killed it, fired at one under the floor.) So many
# ticks without a fight, there and at the ledge's rim while somebody is on that floor, before it goes on
FRONT5 = [(0.8, 1.6, 2.96), (3.4, 1.5, 2.96), (3.7, 0.6, 2.96), (4.0, 0.0, 2.96)]
QUIET5 = 900
BOX85 = ((-4.91, -1.74, 1.18), (1.98, 3.41, 1.84))
# those on its lower floor called up. The first six stand there with their eyes elsewhere: two at the slope's foot
# on either side, one behind them, two under the slope's head and one beside those, and none had seen the unit in 900 ticks.
# So it goes to the slope's head (CALL5's end), a grenade or two down to its foot (FOOT5), a shot where it holds none, and is
# back at the front before they come up between the walls. So many ticks quiet before each call, and so many calls that
# nobody came after before it goes down itself
CALL5 = [(4.0, 0.0, 2.96), (2.0, 0.0, 2.96), (0.4, 0.0, 2.96), (-0.5, 0.0, 2.96)]
FOOT5, CALL_QUIET5, CALLS5 = (-4.3, 0.0, 1.2), 300, 3
# the roof over the slope, where a hurt unit goes: by one of the two lanes beside it (the side with the fewer enemies: 1 or -1)
# to its back end and up from there; and the way from it to the front, off its front edge. (A run came there by
# chance with its shield gone: few see that place, they come up one at a time, and shield and body filled up again)
ROOF5 = [(3.4, 1.5, 2.96), (0.8, 1.6, 2.96), (-3.8, 1.4, 3.56), (-4.2, 0.6, 3.56), (-3.6, 0.0, 3.72), (-2.4, -0.1, 4.3)]
OFF5 = [(-2.4, -0.1, 4.3), (0.2, -0.3, 4.89), (2.2, -0.3, 4.89), (3.1, 0.0, 2.96), (4.0, 0.0, 2.96)]
ACROSS5 = 4.7
HINTS.update({
    2003: [(167.4, 951.2, -5.43), (190.0, 950.6, -5.43), (212.0, 950.6, -5.43), (229.0, 950.4, -5.3)],
    2004: [(229.0, 950.4, -5.3), (253.0, 950.4, -4.5)],
    2005: [(253.0, 950.4, -4.5), (272.0, 949.6, -2.8)],
    2006: [(272.0, 949.6, -2.8), (291.0, 949.6, -0.6)],
    2007: [(291.0, 949.6, -0.6), (309.0, 949.6, 1.9)],
    2008: [(309.0, 949.6, 1.9), (316.0, 950.0, 2.9), (332.0, 951.0, 5.1)],
    2009: [(332.0, 951.0, 5.1), (358.0, 951.6, 8.6), (377.0, 951.0, 10.8)],
    # (at x 385 a wall stands across the road from y 944 to 949.5: by its north end. Then two crates at (394, 953.7) and
    # (395, 952.1), and from x 404 to 408 the hole, y 946 to 950: a run fell through it three times)
    2011: [(377.0, 951.0, 10.8), (383.5, 951.6, 11.4), (388.5, 951.4, 11.9), (393.0, 949.6, 12.2), (397.2, 949.6, 12.5)],
    2010: [(397.2, 949.6, 12.5), (400.0, 951.6, 12.7), (402.0, 952.5, 12.8)],
    2012: [(402.0, 952.5, 12.8), (407.5, 952.7, 13.08), (412.0, 953.0, 13.2)],
    2063: [(412.0, 953.0, 13.2), (431.85, 953.05, 13.32), (455.45, 953.05, 12.63), (466.0, 951.6, 11.85),
           (479.05, 951.6, 10.66), (502.65, 951.4, 7.82), (522.0, 951.8, 5.12), (532.0, 951.8, 3.68), (549.85, 950.0, 1.15),
           (561.0, 947.6, -0.35), (571.0, 948.0, -1.6), (585.25, 946.45, -3.16), (597.0, 946.25, -4.2)],
    2016: [(597.0, 946.25, -4.2), (608.85, 946.25, -4.93)],
    2087: [(608.85, 946.25, -4.93), (620.65, 946.25, -5.33), (631.0, 949.0, -5.37)],
    2014: [(631.0, 949.0, -5.37), (640.4, 950.5, -5.43), (659.2, 950.6, -5.43), (675.0, 949.6, -5.43)],
    2015: [(675.0, 949.6, -5.43), (684.4, 948.4, -5.43), (697.0, 946.8, -5.43)],
    2078: [(697.0, 946.8, -5.43), (705.85, 947.05, -5.44), (720.0, 946.85, -7.5)],
    2079: [(720.0, 946.85, -7.5), (728.85, 946.85, -9.2), (736.5, 946.4, -10.6)],
    2080: [(736.5, 946.4, -10.6), (746.0, 947.0, -12.47), (756.0, 945.4, -14.4), (764.0, 944.2, -15.95), (769.8, 942.2, -17.0)],
    2017: [(769.8, 942.2, -17.0), (779.0, 941.4, -17.4)],
    2113: [(779.0, 941.4, -17.4), (782.7, 940.8, -17.4)],
    2114: [(782.7, 940.8, -17.4), (790.0, 937.4, -17.4), (795.2, 934.5, -17.4), (799.6, 929.4, -17.43), (805.5, 925.6, -17.43),
           (815.5, 919.1, -17.43), (818.0, 914.0, -17.43), (820.8, 906.4, -17.43), (828.3, 902.4, -17.43)],
    2073: [(828.3, 902.4, -17.43), (832.6, 898.0, -17.4), (833.3, 895.4, -17.4)],
    # (the ramp goes up from the west only, beside a face 0.5 high: a run pushed at that for 1,300 ticks)
    2065: [(833.3, 895.4, -17.4), (832.0, 894.7, -17.4), (832.3, 894.0, -17.38), (833.4, 893.2, -16.95),
           (834.8, 892.2, -16.27), (836.2, 891.4, -16.23), (837.9, 890.6, -16.23)],
    2067: [(837.9, 890.6, -16.23), (838.5, 890.2, -16.23)],
    2071: [(838.5, 890.2, -16.23), (839.2, 889.7, -16.32), (840.9, 888.6, -17.19), (842.3, 887.5, -17.43),
           (844.1, 886.3, -17.43), (846.4, 884.4, -17.43), (848.1, 882.6, -17.43)],
    2068: [(848.1, 882.6, -17.43), (847.8, 879.8, -17.43)],
    2069: [(847.8, 879.8, -17.43), (848.0, 878.2, -17.43), (847.8, 876.2, -17.43), (847.7, 874.1, -17.43)],
    2070: [(847.7, 874.1, -17.43), (846.9, 872.9, -17.21), (846.8, 871.5, -17.11), (846.9, 870.0, -17.17)],
    2072: [(846.9, 870.0, -17.17), (847.6, 868.0, -17.43), (847.6, 866.0, -17.43), (847.2, 864.2, -17.43),
           (846.7, 862.9, -17.43)],
    2019: [(846.7, 862.9, -17.43), (846.1, 862.0, -17.43), (845.4, 862.1, -17.05), (844.0, 862.0, -16.23, "jump"),
           (842.8, 861.4, -16.23), (842.4, 859.4, -16.23)],
    2018: [(842.4, 859.4, -16.23), (841.8, 858.6, -16.23)],
    2074: [(841.8, 858.6, -16.23), (840.4, 857.4, -16.23), (840.2, 856.3, -16.23), (839.2, 855.6, -16.17), (838.4, 855.8, -16.1),
           (837.0, 856.7, -15.75), (835.4, 857.5, -15.75), (833.9, 858.2, -15.75), (832.6, 858.4, -15.2), (831.4, 858.2, -14.55),
           (830.8, 857.2, -14.52)],
    2020: [(830.8, 857.2, -14.52), (830.5, 855.4, -14.52), (829.8, 854.7, -14.2), (828.7, 854.4, -13.95), (827.3, 853.2, -13.8),
           (826.7, 851.6, -13.5), (826.3, 849.0, -12.9)],
    # (from here on in the level's second structure, planned and not walked yet: a passage south to a platform over a yard)
    2108: [(826.3, 849.0, -12.9), (826.95, 843.2, -12.05), (826.6, 841.0, -12.7), (826.05, 837.05, -14.33)],
    2022: [(826.05, 837.05, -14.33), (827.6, 834.5, -14.57), (827.2, 833.2, -14.65), (821.9, 833.05, -14.57)],
    2023: [(821.9, 833.05, -14.57), (820.85, 832.05, -14.52), (821.45, 831.45, -17.71), (826.05, 828.05, -17.92),
           (826.05, 816.25, -18.0), (824.65, 805.65, -17.92), (822.05, 800.05, -17.92), (826.5, 791.5, -19.0)],
    # (from the yard to the building clear of what the level places there: scenery 1.3 in radius at (820.2, 785.0), posts round
    # the passage's room, two crates in the building's entrance)
    2024: [(828.05, 790.05, -19.62), (816.25, 789.05, -19.29), (808.05, 788.05, -18.31), (807.45, 787.05, -18.72),
           (807.85, 786.25, -19.07), (811.65, 784.65, -20.0), (821.45, 783.25, -20.9), (833.25, 781.05, -21.46),
           (840.05, 778.05, -21.6), (851.85, 773.65, -21.73), (858.05, 771.05, -21.82), (862.05, 770.05, -21.82),
           (868.05, 769.25, -21.82), (872.05, 764.85, -21.82)],
    2025: [(872.05, 764.85, -21.82), (875.05, 764.65, -21.82), (879.65, 768.85, -21.82), (886.05, 770.05, -22.31),
           (897.85, 768.25, -22.31), (898.05, 756.25, -21.61)],
    2039: [(898.05, 756.25, -21.61), (898.05, 744.45, -20.44), (899.05, 734.5, -18.9), (903.4, 729.6, -18.4), (903.4, 720.0, -18.4)],
    2040: [(903.4, 720.0, -18.4), (911.85, 712.05, -18.53), (923.85, 706.65, -18.53)],
    2034: [(923.85, 706.65, -18.53), (930.05, 706.4, -18.53), (937.0, 706.9, -18.53)],
    2038: [(937.0, 706.9, -18.53), (950.0, 707.4, -18.5)],
    2041: [(950.0, 707.4, -18.5), (962.0, 707.4, -18.5), (971.85, 707.4, -18.53)],
    # (into a building, and up its stair: script 299 waits for 29, 32 and 36 in turn, 291 for 31 and then 33, whose box
    # reaches from the ground to the deck on top)
    2029: [(971.85, 707.4, -18.53), (983.65, 711.85, -18.37), (988.05, 712.0, -18.37)],
    2032: [(988.05, 712.0, -18.37), (990.45, 711.45, -18.37), (993.45, 710.25, -17.87), (993.65, 707.65, -17.87),
           (994.25, 707.45, -17.75)],
    2030: [(994.25, 707.45, -17.75), (997.85, 707.45, -16.17), (998.25, 708.85, -15.95)],
    2031: [(998.25, 708.85, -15.95), (998.25, 711.65, -14.47), (997.25, 712.25, -14.29)],
    2036: [(997.25, 712.25, -14.29), (991.5, 712.2, -12.77), (985.85, 712.05, -12.77), (985.45, 710.65, -12.77),
           (985.65, 706.65, -11.32), (990.45, 703.45, -10.91)],
    2033: [(990.45, 703.45, -10.91), (988.05, 711.0, -11.07)],
    # (through the doors that script 298 unlocks, once global 33 is set: Driver.hold)
    2061: [(988.05, 711.0, -11.07), (999.85, 710.45, -11.07), (1004.05, 710.05, -11.07), (1010.05, 710.05, -10.85)],
    2105: [(1010.05, 710.05, -10.85), (1014.05, 709.65, -9.37), (1015.05, 708.45, -9.37), (1015.25, 702.25, -7.67),
           (1016.65, 701.85, -7.66), (1021.65, 701.25, -7.17), (1023.1, 700.4, -7.17)],
    # (crates stand along the passage's east side, x 1024, at its west one at (1021.9, 663), along the bridge's north side as
    # far as x 1038 and along its south one from 1051 to 1069)
    2076: [(1023.1, 700.4, -7.17), (1022.9, 697.0, -7.17), (1022.9, 688.65, -7.17)],
    # (its west wall comes 0.4 nearer from y 675 on: a run, drifted to x 1021.9 on the one long line there was here, pushed at
    # that corner, and the step to the side from it went off the open east side at x 1024.5)
    2089: [(1022.9, 688.65, -7.17), (1022.7, 683.5, -7.17), (1023.1, 680.5, -7.17), (1023.2, 677.5, -7.17), (1023.2, 674.5, -7.17),
           (1023.2, 671.0, -7.17), (1023.0, 667.0, -7.17)],
    # (the bridge is open on its south side, y 641.1: a run, on a line of 12 at y 641.8, went off it twice at x 1033)
    2066: [(1022.9, 667.0, -7.17), (1023.0, 663.0, -7.17), (1022.9, 657.0, -7.17), (1022.9, 652.5, -7.17), (1022.9, 648.5, -7.17),
           (1023.2, 644.5, -7.17), (1023.7, 642.6, -7.17), (1027.0, 642.3, -7.17), (1030.5, 642.2, -7.17), (1034.0, 642.3, -7.17),
           (1037.5, 642.3, -7.17), (1041.0, 642.4, -7.17), (1044.5, 642.5, -7.17), (1048.25, 642.6, -7.17)]})
# the weapon it keeps beside them, type 2 here (the third level's type 0, by the definitions' own numbers)
ARMS.update(dict.fromkeys((2022, 2023), ((((825.45, 836.05, -14.54), (820.4, 835.55, -14.5)), (818.0, 829.0, 833.0, 838.0)),)))
# (one of type 6, under the ledge the way comes along: from there by the ledge's end. A run went at it straight from (821, 789),
# and held the button 2.5 away and 1.3 over it)
ARMS[2024] = ((((807.85, 786.25, -19.07), (811.0, 785.2, -19.9)), (804.0, 809.5, 784.0, 792.0)),
              (((811.0, 785.3, -19.9),), (808.5, 822.0, 781.0, 785.8)))
ARMS.update(dict.fromkeys((2105, 2076), ((((1023.8, 698.2, -7.17),), (1022.5, 1025.6, 688.0, 702.0)),)))
ARMS.update(dict.fromkeys((2089, 2066), ((((1021.8, 664.0, -7.17),), (1021.0, 1024.6, 656.0, 672.0)),)))
HINTS["platform5"] = HINTS[2066][:2:-1] + [WAIT5]
HINTS["aboard5"] = [WAIT5] + HINTS[2066][3:] + [(1052.0, 642.5, -7.17), (1056.0, 642.6, -7.17), (1060.0, 642.6, -7.17), (1064.0, 642.5, -7.17),
                                               (1067.5, 642.4, -7.17), (1071.0, 642.2, -7.17), (1073.5, 641.0, -7.17), (1076.0, 640.6, -7.17), (1077.3, 639.4, -7.17), LEDGE5]
DWELL.update(dict((g, 5) for g in GOALS5 if isinstance(g, int)))
GOAL5_START, SCENE5 = (167.35, 951.2), (166.1, 957.1)       # (and where the unit stands in its opening scene)
# ---- the level after that: 123 trigger volumes, a tower that is gone down from its top floor, z 75, to z 26. Its
# goals are its volumes' numbers + SIXTH, its frame the world's own, but for START4's height, which places of the levels
# before are kept over; the ways below are written with the world's heights. Two opening scenes come first, both of which the
# A button skips, with the unit 160 away from its start; its play begins at GOAL6_START with the ticks at 7
SIXTH, VOLUMES6 = 3000, 123
START6, GOAL6_START = (0.0, 0.0, START4[2]), (121.87, -1.94)
FRIENDS6 = (3,)
# down the ramp on the south side to the lower floor (volume 3); its door (228) has power once the scripts have said their
# lines; the lock behind it (volume 5) shuts, the level goes over to its structure 3, and the door beyond (229) opens; over
# the stairs on the north side and down the long ramp there, round its foot, and back west under it to the lift (222), which
# comes up when the room is won. It is an open plate, 1.5 by 3.4, that goes down once its control, at its east edge, is used
GOALS6 = (3003, "door6", 3005, "lock6", 3009, 3010, 3011, 3012, 3013, 3014, "lift6", "west6", 3016, "ride6", 3025, "panel6",
          "arena6",
          3047, 3048, 3049, 3051, 3054, 3058, 3059, 3062, 3064, 3065,
          3066, 3067, 3069, 3071, "halls6", 3074, "board6", "fly6", "siege6", 3121, "end6")
# (in the lock well past its first door, which stays open for whoever is near it: from 1.7 off a run kept it open for 3,000
# ticks. A block stands in the lock's middle, and the friends that come along stand on its north side)
DOOR6, LOCK6, WAIT6, LIFT6 = (96.6, 0.1, 70.0), (102.5, -0.4, 70.0), (126.3, 0.1, 64.5), (122.95, 0.0, 64.5)
WEST6 = (121.2, 0.0, 64.5)
# (the lower room's later waves come only once the great machine at its east end, 242, has left its place 0: either control
# beside it does that, 244 on the south side or 245 on the north, 0.7 east of here. A run waited 9,000 ticks for them without)
PANEL6, CONTROL6 = (147.6, 6.0, 40.8), (148.3, 6.15, 41.25)
LIFT_CONTROL6 = (123.65, 0.0, 65.1)     # (the lift's own, at the height of the unit's eye)
# the last room's vehicles fly (this level's type 0: the seat is taken from behind). Its friends take the middle one, and the
# scripts wait for the unit in one of the other two, 3.0 to either side. From there round the east side of the lake to the
# landing on its north side, 13 up over its floor and clear of its walls by 1.3 (the boxes that kill, 83 to 86, are over the
# way out); and a place in volume 121 before the landing's door, where the unit ends the level on foot once global 27 is set,
# some 9,400 ticks after volume 80 at the latest
RIDES6, RIDE_SIZE6 = {0: (0.9, (-0.34, 0.0), (180, 140, -140, 110, -110))}, {0: 1.4, 1: 5.2, 2: 0.3, 3: 0.65}
HALL6 = (116.8, 0.0, 26.5)
FLY6 = ((100.0, 0.0, 28.0), (80.0, 20.0, 36.0), (55.0, 60.0, 48.0), (40.0, 95.0, 58.0), (26.0, 125.0, 60.0), (20.0, 139.0, 58.0),
        (8.0, 139.5, 55.4))
LAND6 = (6.5, 138.6, 53.9)
HIDE6 = (13.8, 134.6, 52.1)     # (on the landing's sloped rim, out of the sight of those on it: a run's shield came back there)
# (eight stand on the landing and four fly round it, but the waits before global 27 have limits, 4,000 and 3,600 and 1,800 ticks,
# whoever is left: so the unit flies into volume 80 first, back into the last room, and to the landing once 27 is set)
PEEK6 = FLY6[:5] + FLY6[:4][::-1] + ((114.6, 0.0, 27.4),)
# narrow floors with nothing beside them: the box they are in and how low it goes, and what of it a fight's step may end on
# (the long ramp, 1.2 wide: a run stepped off it with half of six beaten; the lane at its foot; and beside the hole west of it)
NARROW6 = (((118.6, 137.0, 4.6, 7.6, 66.0), (118.6, 137.0, 5.6, 6.4)), ((138.9, 141.6, 2.0, 3.9, 63.5), (139.95, 140.6, 2.0, 3.9)),
           ((136.7, 139.6, -0.8, 2.6, 63.5), (136.7, 139.6, 0.85, 1.7)))
# (the seventh level's: the bridge from its lift's foot to the west side hall, 2.0 wide, off whose south side a run's side step
# went with its shield at 0.96; the lift's plate; and the gangway to it from the passage, 1.9 wide, its end over the shaft: two lives
# went there, one at its end after a fight, one over its side for a fallen weapon. None is fetched there)
GANGWAY7 = (-1.6, 1.2, 86.5, 90.8, 51.0)
NARROW7 = (((-8.4, -5.0, 79.0, 85.0, 21.0), (-8.4, -5.0, 81.5, 82.7)), ((-5.0, 5.6, 77.0, 87.0, 21.0), (-5.0, 3.2, 78.4, 86.0)),
           (GANGWAY7, (-0.7, 0.3, 87.9, 92.0)))
_WAYS6 = {
    3003: [(121.9, -1.9, 75.0), (114.1, -5.9, 75.0), (116.1, -7.9, 75.0), (112.1, -8.9, 74.7), (100.3, -8.9, 70.77),
           (98.1, -8.9, 70.03), (94.1, -6.9, 70.0), (94.3, -0.3, 70.0)],
    "door6": [(94.1, -6.9, 70.0), (94.3, -0.3, 70.0), DOOR6],
    3005: [(94.3, -0.3, 70.0), (97.1, 0.1, 70.0), (98.7, 0.1, 70.0), (100.1, 0.7, 70.0)],
    "lock6": [(98.7, 0.1, 70.0), (99.3, -0.6, 70.0), (100.0, -1.4, 70.0), (101.4, -1.5, 70.0), (102.3, -0.7, 70.0), LOCK6],
    # (the stair is 1.0 wide, y 4.1 to 5.1, with a curb on its south side: straight onto it from its foot, and from the
    # floor beside it back round to that foot. A run walked at its top from beside it for 4,500 ticks)
    3009: [LOCK6, (104.5, 0.1, 70.0), (106.5, 0.1, 70.0), (107.1, 2.9, 70.0), (107.1, 4.55, 70.0), (108.5, 4.55, 70.0),
           (112.2, 4.55, 71.5)],
    3010: [(112.7, -0.6, 70.0), (110.6, 3.2, 70.0), (107.1, 3.3, 70.0), (107.1, 4.55, 70.0), (108.5, 4.55, 70.0),
           (112.2, 4.55, 71.5), (113.0, 4.7, 71.5), (114.1, 5.9, 71.4),
           (117.5, 6.1, 70.0), (118.3, 6.1, 70.0), (118.9, 6.1, 70.85, "jump"), (121.0, 6.0, 70.4), (124.0, 6.0, 69.6)],
    3011: [(124.0, 6.0, 69.6), (128.1, 6.0, 68.68), (133.0, 6.0, 67.6)],
    # (the lane down at the ramp's foot is 1.0 wide, x 139.8 to 140.7, with nothing beside it: a run cut its corner and fell)
    3012: [(128.1, 6.0, 68.68), (138.2, 6.2, 66.7), (138.3, 4.7, 66.0), (139.9, 4.5, 65.2), (140.3, 4.2, 65.0), (140.3, 2.9, 64.5),
           (140.2, 1.4, 64.0)],
    # (a hole in the middle of the way back west, x 137 to 139, y under 0.6 on either side: a run fell into it once)
    3013: [(138.3, 4.7, 66.0), (139.9, 4.5, 65.2), (140.3, 4.2, 65.0), (140.3, 2.9, 64.5), (140.2, 1.4, 64.0),
           (138.5, 1.3, 64.0), (136.3, 1.15, 64.0), (132.9, 0.5, 64.5), (132.1, 0.1, 64.5)],
    3014: [(136.3, 1.15, 64.0), (132.9, 0.5, 64.5), (132.1, 0.1, 64.5), (130.3, 1.1, 64.5), (126.3, 0.1, 64.5)],
    "lift6": [(132.1, 0.1, 64.5), (130.3, 1.1, 64.5), WAIT6],
    # (a rail closes its east side; on the west the floor comes to 0.3 of it)
    "west6": [(130.3, 1.1, 64.5), WAIT6, (126.1, -2.1, 64.5), (124.5, -3.1, 64.5), (121.6, -3.1, 64.5), (121.0, -1.5, 64.5), WEST6],
    3016: [WEST6, LIFT6],
    # the room at its foot: over the rail on its south side to the floor 2.3 lower, and, once every wave there is beaten, back
    # west through the door under the lift (238)
    3025: [(122.95, 0.0, 42.7), (123.7, -1.7, 42.3), (123.5, -2.5, 42.3), (125.3, -3.3, 42.3), (128.3, -2.1, 42.3), (129.3, -2.9, 42.35),
           (129.9, -2.9, 40.0), (131.9, -3.7, 40.0)],
    "panel6": [(131.9, -3.7, 40.0), (129.7, -1.9, 40.0), (130.3, 0.3, 40.2), (142.1, 0.3, 40.8), (145.1, 0.1, 40.8), (147.5, 5.0, 40.8), PANEL6],
    3047: [PANEL6, (147.5, 5.0, 40.8), (145.1, 0.1, 40.8), (142.1, 0.3, 40.8), (130.3, 0.3, 40.2), (126.9, 0.1, 40.0), (125.5, 0.1, 40.0)],
    3048: [(126.9, 0.1, 40.0), (125.5, 0.1, 40.0), (124.1, 0.1, 39.82), (123.1, 0.1, 39.32), (121.1, 0.1, 38.5)],
    3049: [(121.1, 0.1, 38.5), (118.5, -0.9, 38.5), (118.4, -3.2, 38.5), (119.1, -3.9, 38.5), (118.9, -4.9, 38.4), (119.1, -6.9, 37.4),
           (119.3, -9.1, 37.0), (119.5, -9.9, 37.0), (124.0, -9.9, 35.7)],
    3051: [(124.0, -9.9, 35.7), (126.5, -9.9, 35.5), (126.9, -8.3, 35.5), (127.3, -5.9, 35.5)],
    # the hall of pillars, the ramp hall past its door (240), two stairs down round the shaft (31.0, then 29.5 and 28.0), and the
    # lowest floor's first door (241)
    3054: [(127.3, -5.9, 35.5), (128.9, -5.3, 35.5), (129.9, -3.9, 35.5), (133.7, -3.5, 35.5), (136.1, -3.3, 35.5), (137.5, -1.5, 35.5),
           (143.7, -0.1, 35.5), (147.1, 0.1, 35.5), (149.1, 0.1, 35.5)],
    3058: [(147.1, 0.1, 35.5), (149.1, 0.1, 35.5), (151.1, 0.5, 35.5), (157.9, 0.1, 34.0), (157.9, 5.9, 34.0), (158.9, 7.3, 34.0),
           (155.5, 8.1, 33.7)],
    3059: [(158.9, 7.3, 34.0), (155.5, 8.1, 33.7), (152.1, 8.1, 32.5), (151.1, 5.9, 32.5), (151.1, 1.5, 31.0)],
    3062: [(151.1, 5.9, 32.5), (151.1, 1.5, 31.0), (151.4, -0.1, 31.0), (151.1, -2.9, 30.78), (151.1, -5.9, 29.5), (152.1, -7.5, 29.5),
           (154.1, -7.9, 29.0), (158.5, -7.5, 28.0)],
    3064: [(154.1, -7.9, 29.0), (158.5, -7.5, 28.0), (159.1, -3.5, 27.03), (158.5, 0.1, 26.5), (156.5, 0.7, 26.5), (156.3, 1.5, 26.5),
           (155.5, 2.7, 26.5), (153.5, 2.5, 26.5), (152.9, 0.5, 26.5), (150.3, 0.7, 26.5), (149.9, 0.1, 26.5), (148.1, 0.1, 26.5)],
    3065: [(149.9, 0.1, 26.5), (148.1, 0.1, 26.5), (144.5, 0.1, 26.5), (143.8, -4.5, 26.5), (143.8, -6.3, 26.5)],
    3066: [(144.5, 0.1, 26.5), (143.8, -4.5, 26.5), (143.8, -6.3, 26.5), (141.3, -8.1, 26.5), (138.4, -10.9, 26.5), (137.1, -11.9, 26.5)],
    3067: [(141.3, -8.1, 26.5), (138.4, -10.9, 26.5), (137.1, -11.9, 26.5), (134.5, -12.9, 26.5), (131.5, -12.9, 26.5)],
    3069: [(134.5, -12.9, 26.5), (131.5, -12.9, 26.5), (131.5, -5.5, 26.5), (130.9, -4.9, 26.5)],
    3071: [(131.5, -5.5, 26.5), (130.9, -4.9, 26.5), (130.9, -3.7, 26.5), (131.5, -1.3, 26.5), (130.9, -0.1, 26.5), (127.1, -0.1, 26.5)],
    "halls6": [(130.9, -0.1, 26.5), (127.1, -0.1, 26.5), (123.1, 0.1, 26.5), (120.5, 2.7, 26.85), (120.7, 4.8, 27.95), (122.5, 6.4, 28.0),
               (122.6, 8.5, 28.0)],
    3074: [(122.5, 6.4, 28.0), (122.6, 8.5, 28.0), (116.1, 9.1, 26.5), (115.0, 8.6, 26.5), (115.0, 6.2, 26.5), (115.1, 0.0, 26.5)],
    "board6": [(115.0, 6.2, 26.5), (115.1, 0.0, 26.5), HALL6],
    "siege6": [LAND6, (11.5, 137.5, 53.9), HIDE6],
    3121: [HIDE6, (11.5, 137.5, 53.9), LAND6, (3.6, 139.6, 53.9), (0.0, 138.4, 53.9)],
    "ride6": [(126.1, -2.1, 64.5), (124.5, -3.1, 64.5), (121.6, -3.1, 64.5), (121.0, -1.5, 64.5), WEST6, LIFT6],
}
HINTS.update(dict((g, [(q[0], q[1], round(q[2] - START6[2], 2)) + tuple(q[3:]) for q in way]) for g, way in _WAYS6.items()))
LEADS[3074] = [([(x, -y, z) for x, y, z in HINTS[3074][:-1]], len(HINTS[3074]) - 1)]      # (from the south door, the same turned over)
DWELL.update(dict((g, 5) for g in GOALS6 if isinstance(g, int)))
# ---- the level after that: 130 trigger volumes, the same tower, in the world's own frame too; it begins behind the
# landing's door. A corridor with two walls across it, each open at one end only (1.0 wide, the first on the east side, the
# second on the west); a room (volume 14) whose waves come until thirty have been there, or 8,000 ticks are over, while its
# far door (370) is held shut; a shaft with a lift (385), 11 by 9.5, which goes down by itself in steps, each of which waits
# for the unit to stand on it; and at its foot the way round by the west side to a hall 24 long
SEVENTH, VOLUMES7, GOAL7_START = 4000, 130, (1.08, 136.01)
FRIENDS7 = (3, 7)
GOALS7 = (4013, 4014, "hall7", 4016, "mouth7", "lift7", 4018, 4019, 4020, 4021, "yard7", 4022, "door7",
          4024, 4026, 4029, 4030, 4031, 4032, "core7", 4035, "ride7", "cut7", "down7", "core8", 4049,
          "fall7", 4050, 4051, 4053, "scene7", "fly7", "land7", 4057, 4065, 4064, 4063, 4068, 4067, 4076, 4077, 4073, 4074, 4075,
          4091, 4083, "boss7", "end7")
WAIT7, LIFT7 = (0.3, 109.5, 52.0), (0.0, 83.0, 51.8)
# (the hall's stand is behind the wall at its north end, seen from 14 in a hundred places of its floor; the first one, in its middle,
# was seen from 50, and it lost its life there twice)
YARD7, DOOR7, MOUTH7 = (0.0, 67.0, 20.0), (2.0, 38.7, 20.0), (0.5, 91.2, 52.0)
# (before the core's south door, 388, which opens for whoever is near it: half of the core's floor sees this place)
CORE7 = (0.1, -12.5, 25.0)
# (the lift in the core's middle, 372: its plate comes down to the upper floor's ramp once the unit has been on that floor. The
# place beside it until then, the one on it, and its control, 360)
SIDE7, PLATE7, CONTROL7 = (-1.9, -4.3, 32.1), (0.0, 0.5, 32.4), (0.0, 1.5, 33.0)
# (behind the corner at the foot of the last building's ramp before volume 67, and the squads that go up it as the unit comes)
LEE7, RAMP_SQUADS7 = (157.3, -7.9, 28.0), (109, 110)
# (the floor at that lift's top, z 92.1 in the middle and 93.65 on the ring round it, with nothing between the two but three
# necks. The great machine over it hangs by three parts, script objects 378 to 380, which only a blade cuts; each has a mark on
# it where it is cut, objects 93, 92 and 91. Three blades lie there. WEB7: ways from the plate to each side and from side to side)
STRIKE7 = 2.2         # (a blow with the blade there: at an enemy this near)
PARTS7, BLADES7 = {378: 93, 379: 92, 380: 91}, ((10.47, 2.66, 93.65), (-4.58, -6.70, 92.1), (-8.36, 5.46, 93.65))
# (the floor itself, one object that hangs by a point far over it: 392 until the third cut and 393, let down by 2.5, from then on)
FLOOR7, HANG7 = (392, 393), (0.0, 0.0, 114.8)
ALL7 = tuple(PARTS7) + tuple(PARTS7.values()) + FLOOR7
_WEST7 = ((-1.5, 3.1, 92.1), (-1.1, 4.7, 92.1), (-1.1, 5.9, 92.1), (-1.3, 7.3, 92.1), (-3.7, 7.5, 92.1), (-5.1, 6.9, 92.52),
          (-6.3, 6.9, 93.35), (-7.9, 6.7, 93.65), (-10.5, 5.3, 93.65), (-9.9, 2.7, 93.65), (-8.5, 0.9, 92.47), (-8.3, -0.7, 92.1),
          (-6.5, -3.3, 92.1), (-5.7, -4.7, 92.1), (-4.6, -6.7, 92.1), (-3.5, -7.9, 92.51), (-3.1, -8.9, 93.25), (-2.9, -9.9, 93.65),
          (-1.5, -12.5, 93.65))
_TOP7, _SOUTH7 = (0.1, 0.5, 92.1), (0.0, -14.0, 93.65)
WEB7 = [[_TOP7] + [(side * x, y, z) for x, y, z in _WEST7] + [_SOUTH7] for side in (1, -1)] + \
       [[_TOP7, (side * 1.3, -2.1, 92.1), (side * 3.9, -3.3, 92.1), (side * 5.7, -4.7, 92.1)] for side in (1, -1)] + \
       [[(side * 10.5, 5.3, 93.65), (side * 12.3, 7.1, 93.65)] for side in (1, -1)] + [[(-1.3, 7.3, 92.1), (1.3, 7.3, 92.1)]]
# (that floor as the level's mesh has it: from y 11.1 south every 0.6, the stretches of x that have floor for 0.4 round them, the
# same on both sides of x 0. A fight's step ends on one of them)
TOP_ROWS7 = (((2.8, 3.2),), ((0, 4.6), (6.4, 12.6)), ((0.8, 2.2), (3.8, 5.2), (7, 7.8), (10.4, 13)), ((1, 2), (4, 5), (7.2, 7.6),
             (10.6, 13.4)), ((1, 2), (4, 5), (7.2, 7.6), (10.6, 13.8)), ((0.6, 2.4), (3.6, 5.4), (6.8, 8), (10.2, 14)), ((0, 4.6),
             (6.4, 14.4)), ((0, 1.2), (7, 14.8)), ((0, 1), (7.4, 15.2)), ((0, 1), (7.8, 15.4)), ((8.2, 15.2),), ((1, 1.4), (8.4,
             11.8), (13.6, 15.2)), ((1, 1.8), (8.8, 11.4), (13.8, 15)), ((1, 2), (9.2, 11.2), (13.6, 14.6)), ((0, 2.4), (9.4, 11),
             (13.4, 14.2)), ((0, 2.8), (9.4, 11.6), (12.8, 14)), ((0, 3.2), (11.8, 13.6)), ((0, 3.4), (12, 13.2)), ((0, 3.8), (8.2,
             8.6), (9.4, 9.8), (12, 12.8)), ((0, 4.2), (7.8, 10.4)), ((0, 3), (3.8, 4.6), (7.6, 8.8), (9.8, 11.2)), ((0, 2.4), (7.2,
             8.2), (10.6, 11.6)), ((0, 2.2), (5.2, 5.8), (6.8, 8.2), (10.6, 11.6)), ((0, 2.6), (5, 8.6), (10.2, 11.2)), ((0, 3.6),
             (4.6, 10.8)), ((4.6, 6.8), (8.8, 10.4)), ((5.2, 6.6), (9, 10.2)), ((5, 6.8), (9, 9.8)), ((4.8, 7.6), (8.4, 9.4)),
             ((4.4, 5.6), (7.2, 9)), ((4, 5.2), (7.6, 8.8)), ((3.8, 5.2), (7.6, 8.4)), ((4.4, 5.8), (7, 8.2)), ((4.2, 4.6), (5.2,
             7.6)), ((2.8, 3.2), (5.8, 6.4), (7, 7.4)), ((0, 3.6),), ((0, 3.8),), ((0, 3), (4, 6.2)), ((0, 2.4), (4.6, 6)), ((0,
             2.2), (4.6, 5.6)), ((0, 2), (4.4, 5.2)), ((0, 2.2), (4, 5)), ((0, 4.6),), ((0, 4.2),), ((0, 3.8),), ((0, 3.2),))
# (what of the level an enemy is gone to in, while the goal waits)
ROOMS7 = {"hall7": (-9.0, 9.0, 97.0, 112.4), "yard7": (-8.0, 8.0, 43.4, 68.9), "core7": (-10.6, 10.6, -16.6, 10.6),
          "boss7": (119.0, 152.0, -10.4, 10.4)}
# (from the landing under the core to the hall of the building the sixth level ends in: low along the south, with nothing within 6 of the
# line up to the hall's own frame. Over the middle, beams stand in the way, and a run that came in high sat down on one under the roof)
FLY7 = ((7.0, -26.0, 17.0), (14.0, -29.0, 19.0), (37.0, -27.0, 19.0), (61.0, -25.0, 19.0), (73.0, -17.0, 21.0), (85.0, -11.0, 27.0),
        (91.0, -8.0, 27.6), (98.0, -2.0, 28.2), (110.0, 0.0, 27.4))
STAND8 = (0.1, 7.5, 24.5)       # (in volume 33, inside the core's north door)
_WAYS7 = {
    4013: [(1.1, 136.0, 53.9), (1.9, 135.7, 53.9), (1.95, 134.8, 53.9), (1.9, 133.8, 53.9), (1.6, 131.5, 53.9), (1.6, 128.0, 53.9),
           (0.0, 127.0, 53.9), (-1.7, 126.4, 53.9), (-1.95, 125.4, 53.9), (-1.95, 124.2, 53.9), (-0.8, 123.7, 53.9), (0.0, 122.7, 53.9),
           (0.3, 121.0, 53.9), (1.6, 119.4, 53.9), (1.6, 116.0, 53.9), (1.4, 114.6, 53.9)],
    4014: [(1.6, 116.0, 53.9), (1.4, 114.6, 53.9), (0.3, 112.3, 53.9), (0.3, 111.2, 53.9), WAIT7],
    "hall7": [(0.3, 111.2, 53.9), WAIT7],
    4016: [WAIT7, (1.3, 104.7, 52.0), (0.7, 99.7, 52.0), (0.1, 98.5, 52.0), (0.4, 96.2, 52.0),
           (2.0, 95.4, 52.0)],
    # (three aisles there, y 92.4 to 94.8, the middle one closed half way, the others 0.4 wide at x 2.0 and -2.0: a run pushed at
    # the middle one's end for 1,500 ticks)
    "mouth7": [(0.4, 96.2, 52.0), (2.0, 95.4, 52.0), (2.0, 94.4, 52.0), (2.0, 93.4, 52.0), (2.0, 92.4, 52.0), (2.0, 91.6, 52.0), MOUTH7],
    "lift7": [(0.4, 96.2, 52.0), (2.0, 95.4, 52.0), (2.0, 94.4, 52.0), (2.0, 93.4, 52.0), (2.0, 92.4, 52.0), (2.0, 91.6, 52.0),
              (0.6, 91.3, 52.0), (0.1, 90.3, 52.0), (0.0, 87.0, 51.8), LIFT7],
    # (round the control in the middle of the lift's plate, at (0.0, 82.2): a run pushed at it, and then walked straight, over the side)
    4018: [(2.2, 83.6, 22.0), (0.0, 84.4, 22.0), (-2.2, 83.4, 22.0), (-3.4, 82.3, 22.0), (-5.0, 82.1, 22.0), (-7.0, 82.1, 22.0),
           (-9.7, 82.1, 22.0), (-9.8, 77.0, 22.0)],
    # (from the bridge, through the door at its end: volume 18 reaches out onto it, and a run set back to there pushed at the wall
    # beside the door for 3,000 ticks, twice)
    4019: [(-5.0, 82.1, 22.0), (-7.0, 82.1, 22.0), (-9.7, 82.1, 22.0), (-9.8, 77.0, 22.0), (-9.8, 72.0, 22.0)],
    4020: [(-5.0, 82.1, 22.0), (-7.0, 82.1, 22.0), (-9.7, 82.1, 22.0), (-9.8, 77.0, 22.0), (-9.8, 72.0, 22.0), (-9.8, 66.0, 22.0),
           (-9.8, 62.1, 22.0)],
    # (through the hall's north-west door onto a ledge 2.0 over its floor; planned from here on, not walked yet)
    4021: [(-9.8, 66.0, 22.0), (-9.8, 62.1, 22.0), (-8.9, 60.9, 22.0), (-7.2, 60.9, 22.0), (-6.0, 61.3, 22.0), (-4.5, 61.4, 20.0, "jump")],
    "yard7": [(-2.7, 58.0, 20.0), (-3.1, 61.4, 20.0), (-3.3, 63.7, 20.0), (-1.5, 66.5, 20.0), YARD7],
    4022: [YARD7, (-1.5, 66.5, 20.0), (-3.3, 63.7, 20.0), (-3.1, 58.9, 20.0), (-2.7, 50.0, 20.0), (-2.9, 47.0, 20.0),
           (-2.8, 44.6, 20.0), (-0.5, 44.3, 20.0), (0.0, 43.2, 20.0), (0.2, 42.2, 20.0), (1.4, 41.2, 20.0)],
    # (the room between two doors: the level goes over to another structure there, and script 208 frees the south one, 356. Then
    # a passage, and round the core by the west ramp, up from z 20 to 25, to its south door)
    "door7": [(0.2, 42.2, 20.0), (1.4, 41.2, 20.0), (1.8, 39.6, 20.0), DOOR7],
    4024: [DOOR7, (0.9, 38.1, 20.0), (0.1, 37.1, 20.0), (0.1, 34.0, 20.0), (0.1, 30.0, 20.0)],
    4026: [(0.1, 30.0, 20.0), (0.1, 24.1, 20.0), (-3.0, 20.7, 20.0), (-6.1, 17.3, 20.0), (-6.7, 15.9, 20.0), (-8.5, 15.3, 20.0),
           (-9.1, 13.7, 20.0)],
    4029: [(-9.1, 13.7, 20.0), (-10.3, 12.5, 20.0), (-12.1, 11.7, 20.0), (-13.3, 7.5, 20.0), (-14.8, 6.1, 20.1), (-14.9, 2.0, 21.7)],
    4030: [(-14.8, 6.1, 20.1), (-14.9, 2.0, 21.7), (-14.9, -5.8, 24.8), (-12.7, -8.1, 25.0), (-12.3, -11.5, 25.0)],
    4031: [(-12.7, -8.1, 25.0), (-12.3, -11.5, 25.0), (-9.7, -12.9, 25.0), (-9.1, -14.1, 25.0), (-8.1, -15.7, 25.0), (-5.5, -16.2, 25.0)],
    4032: [(-8.1, -15.7, 25.0), (-5.5, -16.2, 25.0), (-4.1, -16.5, 25.0), (-2.3, -18.1, 25.0), (-1.1, -17.3, 25.0), (-0.7, -16.7, 25.0),
           (-1.1, -14.9, 25.0)],
    "core7": [(-1.1, -14.9, 25.0), (-1.9, -13.6, 25.0), (-1.3, -12.9, 25.0), CORE7],
    # (from where the core's scene puts the unit: through the middle and up two ramps to the floor at z 30, volume 35. A curb
    # shuts the first ramp's foot off from the east, and a post stands in the middle of the floor between them)
    4035: [(-0.1, 7.5, 24.5), (0.9, 6.3, 24.5), (0.9, 1.1, 24.5), (0.4, -4.3, 25.0), (0.95, -4.4, 25.0), (3.1, -3.7, 26.05),
           (4.3, -2.1, 27.0), (4.1, -1.1, 27.45), (3.5, -0.7, 27.5), (1.5, -1.3, 27.5), (-1.5, -1.3, 27.5), (-4.1, 0.9, 27.5), (-4.3, 1.1, 27.55), (-3.7, 3.1, 28.55),
           (-0.7, 6.3, 30.0), (-0.1, 8.5, 30.0)],
    "ride7": [(-0.1, 8.5, 30.0), (-0.7, 6.3, 30.0), (-1.5, 7.3, 30.0), (-3.5, 6.9, 30.0), (-6.1, 4.9, 30.0), (-7.3, 2.3, 30.0),
              (-7.1, 0.7, 30.0), (-2.7, -3.9, 31.65), SIDE7, (-1.1, -4.1, 32.45), (-0.7, -3.5, 32.5), PLATE7],
    # (the core again, from the lift's plate down over the ramps' sides, and out by its north door to a shaft 10 deep)
    "core8": [PLATE7, (-0.7, -3.5, 32.5), (-1.7, -4.3, 32.17), (-3.5, -3.3, 31.19), (-4.3, -1.5, 30.22), (-4.7, 0.3, 30.0),
              (-4.5, 1.5, 27.71), (-3.7, 1.9, 24.85), (-2.3, 3.3, 24.5), (-1.1, 4.7, 24.5), (-0.9, 6.5, 24.5), STAND8],
    4049: [STAND8, (0.1, 9.3, 25.0), (0.1, 11.1, 25.0), (0.1, 13.1, 25.0)],
    "fall7": [(0.1, 11.1, 25.0), (0.1, 13.1, 25.0), (0.1, 14.6, 25.0)],
    # (under the core: round it by the east, between the pillars and the outer wall, for the floor ends on their inner side; to the
    # door on its south side, and through that to the landing)
    4050: [(0.1, 15.5, 14.8), (0.1, 12.9, 15.0), (0.1, 10.3, 15.0), (1.3, 8.7, 15.0), (3.1, 8.1, 15.0), (5.3, 7.5, 14.78),
           (6.7, 6.1, 14.09), (8.5, 4.5, 13.5), (9.9, 3.1, 13.5), (9.9, 1.1, 13.5), (9.9, -0.7, 13.5)],
    4051: [(9.9, 1.1, 13.5), (9.9, -0.7, 13.5), (9.9, -2.7, 13.5), (8.5, -4.3, 13.5)],
    4053: [(9.9, -2.7, 13.5), (8.5, -4.3, 13.5), (7.3, -5.5, 13.2), (4.7, -7.5, 12.07), (3.1, -7.9, 12.0), (0.7, -7.7, 12.0),
           (0.1, -8.7, 12.0), (0.1, -10.7, 12.0), (0.1, -12.7, 12.0)],
    # (the building of the level before, from its hall up to the room its last fight is in: that level's way, turned round)
    4057: [(114.7, -8.2, 26.5), (115.0, -8.7, 26.5), (116.1, -9.1, 26.5), (122.6, -8.5, 28.0), (122.5, -6.4, 28.0),
           (120.7, -4.8, 27.95), (120.5, -2.7, 26.85), (123.1, -0.1, 26.5), (127.1, 0.1, 26.5), (129.1, 0.1, 26.5)],
    4065: [(129.1, 0.1, 26.5), (129.7, -2.1, 26.5), (129.7, -4.5, 26.5), (130.1, -6.7, 26.5), (131.5, -8.5, 26.5), (131.7, -10.7, 26.5),
           (133.1, -12.7, 26.5), (135.3, -12.7, 26.5), (137.1, -11.9, 26.45)],
    4064: [(135.3, -12.7, 26.5), (137.1, -11.9, 26.45), (138.9, -10.5, 26.5), (140.5, -8.9, 26.5), (142.3, -7.3, 26.5), (143.1, -6.9, 26.5)],
    4063: [(142.3, -7.3, 26.5), (143.1, -6.9, 26.5), (144.7, -5.3, 26.4), (146.3, -3.7, 26.5), (146.7, -1.5, 26.5), (148.5, -0.1, 26.5),
           (150.7, 0.7, 26.5)],
    4068: [(150.3, 0.7, 26.5), (152.9, 0.5, 26.5), (153.5, 2.5, 26.5), (155.5, 2.7, 26.5), (156.3, 1.5, 26.5), (156.5, 0.7, 26.5),
           (158.5, 0.1, 26.5), (159.1, -3.5, 27.03), (158.5, -7.5, 28.0), (154.1, -7.9, 29.0), (152.1, -7.5, 29.5)],
    4067: [(154.1, -7.9, 29.0), (152.1, -7.5, 29.5), (151.1, -5.9, 29.5), (151.1, -2.9, 30.78), (151.4, -0.1, 31.0), (151.1, 1.5, 31.0),
           (151.1, 5.9, 32.5)],
    4076: [(151.1, 5.9, 32.5), (152.1, 8.1, 32.5), (155.5, 8.1, 33.7), (158.9, 7.3, 34.0), (157.9, 5.9, 34.0), (157.7, 0.9, 34.0),
           (155.1, 0.1, 34.5)],
    4077: [(155.1, 0.1, 34.5), (152.9, 0.1, 35.5), (149.1, 0.1, 35.5), (147.1, 0.1, 35.5), (144.1, 0.1, 35.5)],
    4073: [(147.1, 0.1, 35.5), (144.1, 0.1, 35.5), (141.7, -0.1, 35.5), (139.7, -1.1, 35.5), (137.9, -2.5, 35.45)],
    4074: [(139.7, -1.1, 35.5), (137.9, -2.5, 35.45), (135.7, -3.5, 35.4), (133.5, -3.5, 35.5), (131.1, -3.5, 35.5)],
    4075: [(133.5, -3.5, 35.5), (131.1, -3.5, 35.5), (129.3, -5.1, 35.5), (128.1, -6.9, 35.5)],
    4091: [(129.3, -5.1, 35.5), (128.1, -6.9, 35.5), (126.7, -8.9, 35.5), (124.5, -9.7, 35.5), (122.1, -9.7, 36.68), (119.9, -9.3, 37.0),
           (119.5, -7.1, 37.3), (119.5, -4.9, 38.4), (119.7, -2.7, 38.5), (120.3, -0.5, 38.5), (122.3, 0.3, 38.92)],
    4083: [(119.7, -2.7, 38.5), (120.3, -0.5, 38.5), (122.3, 0.3, 38.92), (124.7, 0.3, 40.0), (126.1, 0.1, 40.0)],
}
HINTS.update(dict((g, [(q[0], q[1], round(q[2] - START6[2], 2)) + tuple(q[3:]) for q in way]) for g, way in _WAYS7.items()))
DWELL.update(dict((g, 5) for g in GOALS7 if isinstance(g, int)))
# (from the core's lower floor east of the ramp, under it: a run pushed at the ramp's side for 700 ticks and searched after that)
LEADS[4035] = [([(x, y, round(z - START6[2], 2)) for x, y, z in ((8.3, -0.5, 25.0), (7.1, -1.5, 25.0), (5.7, -2.5, 25.0), (1.3, -3.3, 24.65))], 3)]
# to the core's north door from the floor 5.5 above it: a walk held by the curb before the drop beside the ramp had gone up that ramp
# instead. Down the ramp again and off its inner side at its upper end, as a run came down (its outer side, planned with ways.py over
# the mesh, let nobody over)
LEADS["core8"] = [([(x, y, round(z - START6[2], 2)) for x, y, z in ((-1.3, 6.9, 30.0), (-2.0, 6.05, 28.65), (-2.3, 5.45, 24.9), (-1.4, 5.8, 24.5))],
                   len(HINTS["core8"]) - 1)]
# up from the lower room's plateau to the ring round it, 2.3 over its floor, by the ramps beside the two controls: the ways to
# an enemy that stands there (HUNTS6; a run pushed at the wall under one). Down again is over the rail anywhere
_RING6 = [(144.5, 6.4, 42.0), (141.4, 6.2, 42.3), (140.1, 7.5, 42.3), (138.9, 8.3, 42.3), (133.5, 8.3, 42.3), (132.5, 7.5, 42.3),
          (131.5, 6.1, 42.3), (129.1, 7.0, 42.3), (124.5, 6.5, 42.3), (121.0, 6.3, 42.3), (120.7, 4.0, 42.3), (120.5, 0.2, 42.3)]
HUNTS6 = [[(x, y * side, round(z - START6[2], 2)) for x, y, z in [(130.3, 0.3, 40.2), (136.0, 0.3, 40.8), (142.1, 0.3, 40.8),
                                                                  (147.5, 5.0, 40.8), (147.6, 6.0, 40.8)] + _RING6] for side in (1, -1)]
# in through the core's south door and round its middle, by the west and by the east, to an enemy that stands there
HUNTS7 = [[(x, y, round(25.0 - START6[2], 2)) for x, y in [CORE7[:2], (0.1, -9.1)] + way] for way in (
    [(-6.7, -1.5), (-7.9, -1.1), (-8.5, -0.5)], [(2.9, -7.9), (6.3, -5.3), (8.3, -0.5)])]
# weapons beside those ways, of the same two types as the third level's (ways.py --weapons; a type's number is the
# level's own), each with the box whose places have a straight walk to it over the mesh
ARMS4_18 = ((((54.25, 6.85, -1.79),), (53.4, 56.0, 5.6, 8.4)), (((55.85, 7.45, -1.67),), (53.4, 56.0, 5.6, 8.4)))
ARMS4_19 = ((((61.45, 6.45, -1.57),), (60.4, 64.4, 5.2, 7.2)), (((62.65, 6.85, -1.57),), (60.4, 64.4, 5.2, 7.2)))
ARMS4_27 = ((((68.25, 16.25, -1.57),), (68.2, 70.0, 14.0, 19.4)),
            (((69.85, 16.65, -1.57),), (68.2, 70.0, 14.0, 17.8)))
ARMS4_31 = ((((81.45, 39.45, -1.57),), (81.2, 83.0, 37.6, 39.8)), (((79.65, 42.25, -1.57),), (79.4, 82.6, 41.2, 43.2)))
# (on the stair's platform at volume 88 and on the way to 52: the second structure keeps no others by the way)
ARMS4_88 = ((((57.9, 240.7, -5.02),), (54.6, 58.6, 239.6, 244.4)), (((55.85, 241.45, -5.02),), (54.6, 58.6, 239.6, 244.4)))
ARMS4_52 = ((((23.45, 264.05, -7.87),), (20.0, 27.0, 261.0, 266.0)),)
# (the yard's own four: one on its floor and three up the ramp on its west side. Two runs had beaten its
# waves with what their dead enemies let fall, and stood before the gate with none)
RAMP4 = ((9.05, 27.05, -1.57), (7.45, 28.45, -1.36), (7.65, 31.05, -0.06))
ARMS4_YARD = ((((8.45, 23.85, -1.57), (6.85, 24.05, -1.57)), (10.0, 17.0, 12.9, 27.0)),
              (RAMP4 + ((9.45, 32.25, 0.13), (9.45, 32.85, 0.13), (7.85, 33.85, 0.13)), (8.5, 11.5, 14.5, 28.0)),
              (RAMP4 + ((8.25, 31.45, 0.13), (11.05, 31.25, 0.13), (12.45, 29.45, 0.13), (13.85, 28.85, 0.13),
                        (15.85, 24.45, 0.13)), (8.5, 11.5, 14.5, 28.0)))
ARMS.update({"waves4": ARMS4_YARD, "gate4": ARMS4_YARD, 1016: ARMS4_YARD})
ARMS.update({1089: ARMS4_88, 1088: ARMS4_88, 1052: ARMS4_52, 1053: ARMS4_52, 1020: ARMS4_18, 1019: ARMS4_18 + ARMS4_19, 1023: ARMS4_19 + ((((63.85, 8.85, -1.57),), (62.6, 64.2, 7.2, 9.2)),),
             1021: ARMS4_27, 1029: ARMS4_27, 1034: ARMS4_31, 1031: ARMS4_31, 1037: ARMS4_31})
# two boxes' middles in the start's frame, far apart: a run that begins from a kept save (the resume option)
# never sees the play's start, and takes the frame from where these two are read
FRAME_BY = ((12, (24.060, 4.309, -2.100)), (4, (20.704, -80.274, -3.525)))
# how near an enemy begins a fight with no hit, for the goals where one is placed in sight (fight_near for
# the others): past volume 2's switch the first is placed 4.6 from the unit, and comes on slowly
# (45 and 46 are waits for a script's waves of enemies to be beaten: three runs that fought
# were through the first in 525 to 908 seconds, the three that did not in 744 to 2,170)
WAVES = (45, 46)
NEAR = {43: 7.0, 42: 5.5, 17: 5.5, 45: 6.0, 46: 6.0, "aboard5": 8.0, "boss7": 8.0}
# the second level's control box, for a unit that something beside it holds: back from it, forward along the table
# and in from the left, in that level's start frame (as a run came in, at its second walk)
CONTROL_ROUND = ((-0.45, -3.7), (-0.4, -4.75))
# goals gone to past enemies that stand more than the first number above the unit: they are not fought on the
# way, and the unit turns back under the second number's shield (not shield_low). The two that script 346 places
# at volume 43 stand 2.4 above the landing's edge, over volume 42: runs shot it out with
# them from below and lost a full shield in 20 to 280 ticks, four times, 2.3 (about 60 ticks) short of the
# volume. From inside it, 1.5 below them, their frames show the bursts going into the wall under that floor
# (43: any height, and back sooner: a blow of the two there takes what 0.45 leaves)
# (4035, the ramps up the seventh level's core: the three that fly over them are out of reach there, and a step of a fight with them took a
# run off the ramp, down to the lower floor. "ride7", from there to the lift's control: nobody is fought and there is no way back.
# "core8", 4049 and "fall7", from the lift's foot through the core's north door and down the shaft 7 behind it: 14 stood about that
# door and 7 in the core, none of whom the level waits for, and each of two runs that fought there lost a life and 2,000 ticks. 4050
# and 4051, round under the core: a step of a fight went off that landing. Not 4053 behind them: squad 87 waits there with blades, and
# one blow ended a unit that went on past it. UP7, up through the last building: nothing there waits for a fight, and more come the
# longer one lasts, squads 101 to 103 one after the other, till both weapons are dry)
UP7 = (4057, 4065, 4064, 4063, 4068, 4067, 4076, 4077, 4073, 4074, 4075, 4091, 4083)
DASH = {43: (9.0, 0.7), 42: (1.5, 0.12), 17: (1.0, 0.6), 4035: (1.2, 0.25), **dict.fromkeys(("ride7", "core8", 4049, "fall7", 4050, 4051) + UP7, (-99.0, 0.0))}
# goals on whose way nothing is fired either: the view follows whoever is aimed at, the push of the feet follows the view, and the
# floor to the core's lift ends beside its inner corner (two walks of two that aimed at one below went off it there; so did one on the
# top floor, with the blade just taken)
NO_SHOTS = ("ride7", "cut7", "down7", 4050, 4051)
# goals run for over their last stretch, from this far off (flat, and at the box's own height): no fight and no way
# back until the unit is inside. Two squads follow the unit from volume 35's room to volume 4's door. A run
# was set back twice within 4 of that volume: each time it turned to one of the two, broke off with its shield low,
# and was caught again, six times in 580 ticks, for one burst. A body without a shield lasted it 500 ticks there, and
# the stretch is some 200 long; the game wrote a checkpoint soon after volume 4 in a run
# Volume 31's near edge is 10.5 along the way from the platform before volume 21's door, and the lift 24 farther, with
# the hall's first two standing 8 to 9 off, where a burst does them nothing: a run, sent on from its cover with no
# shield left, was 3.6 short of the volume when its 400 ticks were over (the distances are to the boxes' middles)
# (and to the fourth level's volume 52, with both weapons dry only: a run was shot back from 20 off four times
# by the four that stand before it, the only weapon the level keeps between 88 and there at their feet. Its first run came
# there with no shield and 0.26 of its body, and it was dead on the way back; its second, begun 18 off, with 0.64 of the
# shield, and it went on to 53 and past the switch to the third structure)
# (and with both dry past the five that hover 1 to 3 over the way to volume 58 and on from there, where the
# level keeps no weapon by the way: a run's 400 ticks ended 13 short of that volume, with 0.67 of its body left. And from
# 52 to there: one run was over on the ramp to 53, six past the group round 52, and its retreat took it back among them)
RUSH = {4: 10.0, 29: 10.0, 31: 29.5, 26: 23.0, 1052: 24.0}
RUSH_DRY = (1052, 1053, 1002, 1055, 1056, 1057, 1096, 1058, 1097, 1054, 1061, 1060, 1098, 1084, 1063, 1069, 1062, 1064, 1065,
            2024, 2025, 2039)
RUSH.update((g, 60.0) for g in RUSH_DRY[1:])
# (the last tunnel's end is 99 before volume 65's middle. A run left its vehicle there with both
# dry, stood to trade blows with one of squad 123 and then to rest in that one's sight, and all it had went in 900 ticks)
# (and in the fifth level's yard past volume 23, whose far end squad 49 holds: a run came down to it with 15 rounds, twice
# spent them on the first two, stood 7 to 15 off the rest without one, and lost its life there three times)
RUSH[1065], LAST_RUN = 110.0, 905.0
# (and through the hall before volume 29, from x 946 to the niche in its east wall: squad 71's three stand on its galleries,
# 2.4 over the floor and never nearer than 17, and shot a run back and forth in it, two lives of its five there)
# There is no way back in it, nor from the niche: a run's rush was over after its 900 ticks, a blast having thrown it 9 aside, and
# it went 26 back through the hall with 0.44 of its shield, in the sight of all three, and was dead 900 ticks later
RUSH.update({2041: 32.0, 2029: 45.0})
NO_BACK = (2041, 2029, 2032)
# where the unit stands in cover during a wait (Driver.shelter): the goal, and the way to it. Before volume 32: the niche's
# north end, behind its wall's edge and a crate. In the niche's middle the hits took 2.6 shields of two runs in 3,000 ticks
SHELTER = {2032: ((986.9, 713.0, -18.37), (987.45, 714.5, -18.37))}
# a goal no run goes on to: squad 66's five stand in the doorway before volume 41, at (103, 45). A run, still
# on its run past the yard's gate, which each goal by the way had made anew, went in among them to 1.3 before it fought,
# and lost its life there, as a run had (from the gate to volume 37 the same run took nothing from it, in 100 s)
FIGHT_FOR = (1041,)
# before volume 21: the platform that goes down the slope from (9, -78, -4) stands some 400 ticks at its lower end and
# goes up again with whoever is on it: the goal, the box on it there in the start's frame, its highest, and for how long
# the unit may fight on it (a run fought there for 393 ticks, was taken back up with three of them, pushed at
# places below it all the way, and lost its first life at the top, 4,700 ticks)
PLATFORM = {21: ((-4.5, 5.5, -76.0, -66.0), -12.8, 150)}
# goals before which the floor has open edges, and nothing under them: a fight's step there goes only to where the unit
# has walked. A run stepped back from one 2.1 away at (49.7, -80.6), past volume 34, and off the floor (and
# the hall past volume 21, whose platforms and arm have a gap between them that nothing leads up from)
EDGES = (34, 35, 31, 26, "aboard5")      # (the last: the ledge over the street, and the platform's sides)
# goals before which an enemy more than 3.0 over or under the unit is fought too, up to this: the group that opens the
# door before volume 21 flies 3 to 9 over its hall, and runs walked about under it
HIGH = {21: 7.0, "boss7": 5.0}
# the goals at which script 346's two squads cannot die (its script function 293, from volume 43 until device 445 or
# 446 is 0.3 open): only one of theirs within step_away is fought there
# (not of all: squad 60's two, which come down on the unit past volume 2, do die. A run broke its fight with
# them off at 2.2, walked on to 42 with one behind it, was hit in the back from full to 0.4 and went back into it)
UNDYING = (43, 42, 17)
UNDYING_SQUADS = (61, 62)
# goals whose script waits for the fall of these squads alone: while one of theirs is there nobody else is gone to or
# fought (in the seventh level's last room script 364 waits for squad 135; two more, 136 and 137, are as strong, have
# their shields back a moment after the fire has gone over to another, and count for nothing)
ONLY = {"boss7": (135,)}
# the fourth level's two strong ones that come out of the yard's gate, whom nothing from the front harms and no script
# waits for (a run, its weapons dry, went up to one for blows and lost its life to it, 2,462 ticks): not fought
# before these goals but within step_away, and run past once neither stands in the way
ARMOURED = {1016: (31,), 1017: (31,), 1018: (31,)}
# (and two of the same kind in the sixth level's last room: a run spent 30 rounds from 2.7 off on one, for 0.16 of its 2.0. The
# way out goes by them, and the vehicle past the gallery is out of their reach)
ARMOURED.update(dict.fromkeys(("halls6", 3074, "board6"), (100,)))
# (the sixth level's: one beside the lift's top, and two in the room at its foot, of the kind that comes with a whole charge.
# A run came down with 18 of 100 rounds, and there it had nothing but blows left. Not those of type 6: 18 rounds, for which
# it gave away 97. START6's heights, like the ways)
_ARMS6_TOP = tuple(((WAIT6[:2] + (62.93,), q + (62.93,)), (120.0, 131.0, -4.5, 4.6)) for q in ((127.37, 2.2),))
_ARMS6_ROOM = ((((131.9, -3.7, 38.43), (143.16, -5.89, 38.43)), (126.0, 146.0, -9.0, -3.4)),
               (((130.0, 0.1, 38.5), (132.0, 0.1, 39.23), (132.91, 0.93, 39.41)), (126.0, 150.0, -3.0, 3.0)))
ARMS.update({"lift6": _ARMS6_TOP, "west6": _ARMS6_TOP, 3025: _ARMS6_ROOM, "panel6": _ARMS6_ROOM,
             "arena6": _ARMS6_ROOM})
# goals whose way leads to such weapons, to which a unit with nothing left to fire goes on past everybody but one beside it: a run
# fought five at the shaft's foot for 900 ticks with nothing in either hand but its blade; and on the lift, whose
# flying enemies do next to nothing to a shield, it went after one for a blow, over the plate's edge
RUN_DRY = ("lift7", 4018, 4019, 4020, "yard7", 4022)
# (and on the floors under it, of the same kind, each a few steps from the way)
_low6 = lambda *way, box: (tuple((x, y, round(z - START6[2], 2)) for x, y, z in way), box)
_ARMS6_HALL = (_low6((129.7, -1.1, 35.5), (130.5, 3.1, 35.5), (129.5, 5.3, 35.5), (128.54, 5.69, 35.5), box=(127.0, 135.0, -5.0, 6.5)),
               _low6((143.7, -0.1, 35.5), (144.7, 2.9, 35.5), (145.35, 3.58, 35.5), box=(137.0, 147.6, -2.0, 4.0)))
ARMS.update({3054: _ARMS6_HALL,
             3058: (_low6((157.9, 0.1, 34.0), (158.1, 0.9, 34.0), (159.66, 2.31, 34.0), box=(155.0, 160.0, -2.0, 8.0)),),
             3064: (_low6((155.5, 2.7, 26.5), (153.69, 2.17, 26.5), box=(149.0, 160.0, -3.0, 4.0)),),
             3067: (_low6((131.5, -12.9, 26.5), (128.38, -13.0, 26.5), box=(127.0, 138.0, -16.0, -11.0)),),
             3069: (_low6((131.5, -6.9, 26.5), (131.97, -5.34, 26.5), box=(128.0, 133.0, -9.0, 3.0)),)})
ARMS_UNDER.update(dict.fromkeys((3054, 3058, 3064, 3067, 3069), 110))
# (the seventh level's, of the same type 1: eight lie in its first room, two of them near the way, and two more in the hall at the
# shaft's foot. A run came onto the lift with 53 rounds left. Its first gun has 100 and its other weapon is a
# blade, so not before the gun is half spent: a run gave its gun with 99 for one with 80)
_ARMS7_ROOM = (_low6((1.3, 104.7, 52.0), (2.58, 103.11, 52.0), box=(-2.0, 8.0, 100.0, 111.0)),
               _low6((-2.0, 102.6, 52.0), (-3.64, 100.76, 52.0), box=(-7.0, 2.0, 97.0, 111.0)))
_ARMS7_SIDE = (_low6((-9.8, 72.0, 22.0), (-9.3, 70.63, 22.0), box=(-12.5, -8.5, 60.0, 83.5)),
               _low6((-9.8, 69.0, 22.0), (-9.05, 67.86, 22.0), box=(-12.5, -8.5, 60.0, 83.5)))
# (and some of those on the floor of the hall under the ledge, of other kinds, once next to nothing is left: a run fought its third
# wave there with nothing to fire)
_ARMS7_YARD = tuple(_low6(q, q, box=(-7.5, 7.5, 43.0, 69.0)) for q in (
    (-2.45, 66.66, 20.0), (-2.08, 56.55, 20.0), (-2.83, 52.61, 20.0), (2.99, 53.59, 20.0)))
ARMS.update({"hall7": _ARMS7_ROOM, 4016: _ARMS7_ROOM, 4018: _ARMS7_SIDE, 4019: _ARMS7_SIDE, 4020: _ARMS7_SIDE, "yard7": _ARMS7_YARD,
             4022: _ARMS7_YARD})
ARMS_UNDER.update(dict.fromkeys(("hall7", 4016, 4018, 4019, 4020), 60))
ARMS_UNDER.update({"yard7": 8, 4022: 8})
ARMS_UNDER.update({"lift6": 110, "west6": 110, 3025: 40, "panel6": 40, "arena6": 40})
# where the unit fires at enemies that do not see it (Driver.ambush): the goal, and the box in the level's start frame
# (and on the ledge before the fifth level's platform, at those on its upper floor: a run looked at the last one
# there, 5.6 off and at 0.47, for 500 ticks, until its shield was whole again)
AMBUSH = {41: (18.6, 22.0, -46.4, -43.9, -4.6, -3.4), "aboard5": (1072.0, 1077.7, 637.0, 642.0, -7.9, -6.4)}
# and how near: of the rounds at ones that did not see the unit those from 7 and more away took 0.002 of body and
# shield each, from 5 to 7 0.006, and those from 2 to 5 at ones that did 0.03 to 0.05
AMBUSH_REACH = 7.3
# The second level's way from the console to the lift (trigger volume 0), as places of its start frame:
# a run, which rode the lift: back off the console, left round its end, forward to the wall right
# of the doorway, left along it and through the doorway into volume 0.
HINTS2 = {0: [(0.32, -5.29), (0.26, -4.92), (0.63, -4.76), (0.68, -4.55), (0.90, -4.36), (1.42, -4.35),
              (2.17, -4.35), (2.89, -4.25), (2.88, -3.97), (2.87, -3.58), (2.99, -3.31), (3.56, -2.73),
              (4.47, -1.75)],
          # from the lift's top back onto the level above into volume 3 (x 0 to 1.74, y -1.03 to -4.48), along
          # the line the second character takes (y -2.6 to -2.9)
          3: [(4.4, -2.75), (2.5, -2.75), (0.9, -2.75)]}
# the pause screen and its last item, then the dialog's first choice (it opens on its second, cancel); and from
# the main menu to the campaign's saved game (its first entry when there is one, src/settings_and_options_screens.cpp)
QUIT_LINES = ("+1 tap start-button", "+4 tap dpad-down", "+2 tap dpad-down", "+2 tap dpad-down",
              "+2 tap dpad-down", "+3 tap a-button", "+5 tap dpad-up", "+3 tap a-button")
AGAIN_LINES = ("+40 tap a-button", "+25 tap a-button")
SAVE_GOALS = "2"            # run.py --keep-saves asks for save_at at these goals (not 17: the game writes no state
                            # between volume 2's room and there, and two runs went back 1,643 and
                            # 2,505 ticks by it)
SAVE_AGE = 600              # and only with the game's last checkpoint at most this many ticks old (a run's
                            # save before volume 2 put it back 7,448 ticks, and one made the same way, 174); a save put
                            # off for that is made at one of the next SAVE_LATE goals, if a checkpoint is written there
SAVE_LATE = 2
DEFAULTS = {
    "cell": 1.0,            # the search's cell
    "reach": 40,            # cells each way from the search's first
    "start_tick": 200,      # with no fixed next-level steps: the first tick the driver walks at
    "hints": 1,             # walk HINTS first
    "fire": 0,              # hold the trigger on the low platform before volume 13 (1; off: it
                            # changed nothing at the door, and the weapon's climb left the view 34 degrees up)
    "stand13": (18.8, 9.9),  # the stand on the ramp (inside volume 12) until the door is clear
    "hold13_max": 3000,     # ticks after global 21 the stand waits at most for global 37 to clear
    "avoid": ((20.7, -13.9, 2.5),),   # (x, y, radius) of the start frame the search keeps out of
    "shield_low": 0.45,     # under this the unit goes back along its trail to where its shield was full
    "retreat_min": 4.0,     # at least this far back along the trail
    "level2": 1,            # step into the second level's device box at the script's hand-over
    "looks": 1,             # and answer its look tests as they come, in place of the script's pushes in seconds
    "ways": "",             # a way file in port/winplay's form (its ways/level-way.txt): its ways replace HINTS
    "hold2_max": 1500,      # ticks after goal 46 the walk at volume 2 waits at most for script 344's last lines
    "hold17_max": 120,      # ticks after goal 42 the walk at volume 17 waits at most for devices 445 and 446
                            # (unlocked about 60 ticks in; in runs one or the other began to open 75
                            # to 370 ticks in, and the way up to the volume goes through no door)
    "restore_full": 600,    # ticks a restored state stands at most until its shield is full
    "restore_stand": 300,   # ticks it stands more for each earlier set back to the same save (at most five)
    "fight": 1,             # turn the view at the nearest enemy actor and hold the trigger (where actors are read)
    "friends": "2",         # teams beside the player's own that are no enemies (the next level's script allies
                            # team 2 with the player's team 1: its script function 309)
    "fight_range": 9.0,     # an enemy this near is fought once the shield has been hit,
    "fight_near": 4.0,      # an enemy this near begins a fight with no hit (2.5 is too near inside volume 2)
    "fight_close": 3.0,     # and one this near even in the rest after a fight
    "fight_ticks": 4.0,     # the game's ticks between two samples of a fight, at the least (0.4 s at most)
    "calm_ticks": 10.0,     # the game's ticks between two samples of a walk with no enemy near (at most a second)
    "crowd": 3,             # so many within fight_range that see the unit begin one too (0: never)
    "fight_max": 450,       # ticks a fight lasts at most; then fight_rest ticks of the walk before the next
    "fight_well": 150,      # and this many with the shield at 0.8 or more and no enemy within step_away: a
                            # fight that does no harm is not worth its time (0: no such end)
    "fight_rest": 200,
    "fine": 0.38,           # the look stick's deflection for a turn one tick at half deflection would pass (its
                            # dead zone ends at 0.275; 0: half always)
    "turn_most": 30,        # ticks a look push for a wide turn lasts at most (each sample may end it early)
    "dodge": 1,             # in a fight under fire, steps from side to side (2: in every other fight only, to compare)
    "step_away": 2.2,       # in a fight, a step back from an enemy nearer than this (0: none)
    "melee": 1.5,           # and a blow at one this near in front (0: none)
    "throws": 3,            # grenades thrown in one fight at two enemies or more together (0: none)
    "charge": 4,            # full bursts at one target after which the unit goes up to it for a blow (0: never)
    "unseen": 45,           # ticks an enemy must not have seen the unit (a wall between them, most often) before
                            # the fight passes over it (0: never); one within step_away is always fought
    "dry": 4,               # full bursts that take nothing from the target's body or shield before it is left alone
                            # while it stays where it is (0: never; where its vitality is read)
    "take": 1,              # with a weapon dry and no enemy near, one from where an enemy fell (0: never)
    "take_under": 60,       # with only the second dry, when the first has this many rounds or fewer
    "arms_under": 200,      # rounds in both weapons at which the unit goes to weapons the level keeps near (ARMS)
    "swap_bursts": 12,      # full bursts (15 ticks each) at one target before the other weapon (0: never)
    "face": 46,             # from this goal on the view is turned the way the walk goes (-1: never)
    "face_off": 50.0,       # when it is this many degrees or more off it
    "resume": -1,           # a run that begins from a kept save: the goal the save stands before (-1: none)
    "menus": "",            # the way through the menus, each press made once its screen is up: new, saved, levels, shared or
                            # shared-kept (MENU_WAYS), with a difficulty after a colon ("": the script's own presses)
    "save_at": "",          # once each of these goals' ways is open: pause, quit (which writes the state to the
                            # profile) and go on from the save, once a goal ("": never)
    "save_by": 0.0,         # and at this many seconds of the run wherever it is (0: never)
    "jump": 43,             # from this goal on a search's blocked step is made again with a jump (0: never)
    "rest_down": -60.0,     # in a long stand the view goes down to this pitch: the floor alone draws in a
                            # fraction of the time (0: left as it is)
    "quiet": 9.0,           # and so it does on the walk, before the face goal, with no enemy read this near
                            # and no hit for 300 ticks (0: never)
    "model": 1,             # turn the view by the game's own rule for the look stick, where it is read (0: by what
                            # the pushes teach)
    "aim_lag": 0.15,        # seconds from a sample to the stick's move (the sample's own stop, and the script is read
                            # every 0.05 s), and one of the game's ticks more
    "aim_least": 3.0,       # the game's ticks a look push of a fight lasts at the least
    "aim_frames": 1.0,      # the game's ticks from a step of the script to the first turn of the view a sample shows
    "aim_cone": 8.0,        # degrees from a target within which the game's aim help slows the view
    "moving": 1,            # by that rule, fire at an enemy that sees the unit while it walks or goes back (0: only in
                            # a fight, standing)
    "lead": 1,              # aim at where a moving target will be when the push ends
    "ride": 1,              # drive a vehicle that nobody else drives, in the fourth level (0: on foot)
    "ride_near": 16.0,      # and one as far as this is gone to
    "skip": 1,              # the third level's closing scene skipped by the A button (0: watched)
    "aim_log": 0,           # write each sample of a fight's aim to aim.tsv in the run's folder
    "pace_low": 2.5,        # under this many ticks a second over 20 seconds the view is turned away
}


def read_ways(path):
    """A way file in port/winplay's form (its ways/level-way.txt): its `way N` lines, places
    as x y z in threes in the same start frame as port/play's (x forward, y left from the play's start),
    joined in the file's order for each volume N, and its `avoid N x y radius` lines; its other lines (the
    level, the start, the stand and the hold) are left alone. Returns ({volume: [(x, y)...]}, [(x, y, r)])."""
    ways, avoid = {}, []
    with open(path) as f:
        for number, raw in enumerate(f, 1):
            w = raw.split("#")[0].split()
            if not w or w[0] not in ("way", "avoid"):
                continue
            try:
                nums = [float(x) for x in w[2:]]
                n = int(w[1])
            except (ValueError, IndexError):
                raise ValueError("%s line %d: not a way or an avoid line" % (path, number))
            if w[0] == "way":
                if not nums or len(nums) % 3:
                    raise ValueError("%s line %d: a way's places are x y z in threes" % (path, number))
                ways.setdefault(n, []).extend((nums[i], nums[i + 1]) for i in range(0, len(nums), 3))
            elif len(nums) == 3:
                avoid.append(tuple(nums))
            else:
                raise ValueError("%s line %d: an avoid line is: avoid N x y radius" % (path, number))
    return ways, avoid


def shared_row(goal):
    """The row of the level a goal belongs to in the list that the lobby of a campaign for two offers (its first is the third level),
    or None for no goal."""
    lists = [GOALS, GOALS4, GOALS5, GOALS6, GOALS7] + [lv["goals"] for lv in later.LEVELS.values()]
    return next((i for i, goals in enumerate(lists) if goal in goals), None)


def parse_opts(words):
    """--drive-opt NAME=VALUE words over DEFAULTS; a tuple option takes numbers split by commas (and pairs
    or triples split by slashes for avoid)."""
    opts = dict(DEFAULTS)
    for w in words or ():
        name, eq, value = w.partition("=")
        if not eq or name not in DEFAULTS:
            raise ValueError("not a driver option: %r (options: %s)" % (w, ", ".join(sorted(DEFAULTS))))
        old = DEFAULTS[name]
        if name in ("friends", "save_at"):
            opts[name] = ",".join(str(int(x)) for x in value.split(",") if x.strip())
        elif name == "menus":
            way, _, level = value.partition(":")
            if value and (way not in MENU_WAYS or level not in ("",) + MENU_LEVELS):
                raise ValueError("menus takes %s, and a difficulty after a colon" % ", ".join(MENU_WAYS))
            opts[name] = value
        elif isinstance(old, str):
            opts[name] = value
            if value:
                read_ways(value)            # (a file that cannot be read is refused before the run)
        elif name == "avoid":
            opts[name] = tuple(tuple(float(x) for x in part.split(",")) for part in value.split("/") if part)
            if any(len(a) != 3 for a in opts[name]):
                raise ValueError("avoid takes x,y,radius places split by /")
        elif name == "resume":
            opts[name] = value if value in GOALS + GOALS4 + GOALS5 + GOALS6 + GOALS7 + later.ALL_GOALS else int(value)     # (a goal's name or number)
        elif isinstance(old, tuple):
            opts[name] = tuple(float(x) for x in value.split(","))
            if len(opts[name]) != len(old):
                raise ValueError("%s takes %d numbers" % (name, len(old)))
        elif isinstance(old, float):
            opts[name] = float(value)
        else:
            opts[name] = int(value)
    return opts


# ---- the game's reads as numbers

def f1(v):
    """A float as link.py gives it, its four bytes, or a number; None when it is neither."""
    if isinstance(v, (bytes, bytearray)):
        v = struct.unpack("<f", v)[0] if len(v) == 4 else None
    return float(v) if isinstance(v, (int, float)) and not math.isnan(v) else None


def f3(v):
    return struct.unpack("<3f", v) if isinstance(v, (bytes, bytearray)) and len(v) == 12 else None


def s_seat(s):
    """The seat of the sample's state where it is a driver's, or None."""
    seat = s.get("seat")
    return seat if seat and seat["seat"] == 0 else None


def off_line(a, b, p):
    """A place p against the line from a to b, all in the start's frame: (how far beside it, how far along, 0 to 1 and
    past 1, the line's height there)."""
    dx, dy = b[0] - a[0], b[1] - a[1]
    t = max(0.0, ((p[0] - a[0]) * dx + (p[1] - a[1]) * dy) / (dx * dx + dy * dy or 1.0))
    k = min(1.0, t)
    return math.hypot(p[0] - a[0] - k * dx, p[1] - a[1] - k * dy), t, a[2] + k * (b[2] - a[2])


def round_bumps(at, aim, bumps, clear=2.2):
    """The place to drive at from at, for one ahead at aim: beside the first of the bumps (places where the vehicle was
    held, or where another one stands, each with the side to pass it by, 1 left or -1 right, and some with how far) that
    lies less than clear off the line there. By a big one it goes on level with it until it is behind."""
    long = math.hypot(aim[0] - at[0], aim[1] - at[1])
    if long < 0.1:
        return aim
    ux, uy, first = (aim[0] - at[0]) / long, (aim[1] - at[1]) / long, None
    for b in bumps:
        dx, dy = b["at"][0] - at[0], b["at"][1] - at[1]
        ahead, left = dx * ux + dy * uy, dy * ux - dx * uy
        far = b.get("clear", clear)
        if (0.4 if far <= 2.5 else -0.6 * far) < ahead < long + max(1.0, far - 2.0) and abs(left) < far and \
                (first is None or ahead < first[0]):
            first = ahead, b, far
    if first is None:
        return aim
    ahead, b, far = first
    on = max(0.0, 0.8 * far - max(0.0, ahead)) if far > 2.5 else 0.0
    if "clear" in b and ahead > 0.4:            # (wide enough that the straight line there keeps clear of it too)
        far *= min(1.4, math.hypot(ahead, far) / ahead)
    return b["at"][0] - uy * b["side"] * far + ux * on, b["at"][1] + ux * b["side"] * far + uy * on, aim[2]


def along(road, i, t, far):
    """The road's place far ahead of the one a share t along its line from place i - 1 to i."""
    a, b = road[i - 1], road[i]
    at = [a[k] + min(1.0, t) * (b[k] - a[k]) for k in range(3)]
    while True:
        left = dxy(at, road[i])
        if left >= far or i == len(road) - 1:
            k = min(1.0, far / left) if left > 1e-6 else 1.0
            return tuple(at[n] + k * (road[i][n] - at[n]) for n in range(3))
        far, at, i = far - left, road[i], i + 1


def top_floor(x, y):
    """Whether the seventh level's top floor has room for the unit at a place of it (TOP_ROWS7)."""
    k = int(round((11.1 - y) / 0.6))
    return 0 <= k < len(TOP_ROWS7) and any(x0 <= abs(x) <= x1 for x0, x1 in TOP_ROWS7[k])


def under_core(x, y):
    """Whether the landing round the shaft's foot, under the seventh level's core, has floor for 0.4 round a place of it: eight
    straight walks between pillars, the same on both sides of either axis but for the north end, where the shaft comes down."""
    a, b = abs(x), abs(y)
    if b < 3.3:
        return (8.0 if b < 0.5 else 9.2) <= a <= 9.9
    if b < 6.0 or a >= 3.0 and b < 9.6:
        return 11.4 <= a + b <= 14.4 and a <= 9.8
    if b < 10.0:
        return a <= (3.0 if 7.4 <= b <= 9.0 else 0.8)
    if y > 0.0:
        return a <= (0.4 if y < 11.4 else 2.4)
    return a <= (0.5 if y > -11.4 else 2.0)


def read_film(reads):
    """None, or whether a film that plays in front of the screens "may end" by a button or "goes on": the game takes one
    only for a film opened with bit 1, and for one that hides a loading (bit 8) only once that is over (the byte at +3)."""
    state, flags, movie = (reads.get(w) for w in FILM_READS)
    if not isinstance(state, int) or not state & 0xff or not isinstance(movie, int) or not movie:
        return None
    flags = flags if isinstance(flags, int) else 0
    return "may end" if flags & 2 and (not flags & 0x100 or state >> 24 & 0xff) else "goes on"


def f4(v):
    return struct.unpack("<4f", v) if isinstance(v, (bytes, bytearray)) and len(v) == 16 else None


def box(reads, n):
    """Trigger volume n as (forward, left, up, corner, extent), or None when unread or not a box."""
    got = []
    for off in BOX_FIELDS:
        v = f3(reads.get(box_spec(n, off)))
        if v is None or any(math.isnan(x) or abs(x) > 1e6 for x in v):
            return None
        got.append(v)
    vf, vu, vp, ve = got
    if abs(math.sqrt(sum(x * x for x in vf)) - 1.0) > 0.05:
        return None
    vl = (vu[1] * vf[2] - vu[2] * vf[1], vu[2] * vf[0] - vu[0] * vf[2], vu[0] * vf[1] - vu[1] * vf[0])
    return vf, vl, vu, vp, ve


def local(p, b):
    vf, vl, vu, vp, ve = b
    d = [p[i] - vp[i] for i in range(3)]
    return [sum(d[i] * ax[i] for i in range(3)) for ax in (vf, vl, vu)]


def inside(p, b):
    loc = local(p, b)
    return all(0.0 <= loc[k] <= b[4][k] for k in range(3))


def centre(b):
    vf, vl, vu, vp, ve = b
    return tuple(vp[i] + vf[i] * ve[0] / 2 + vl[i] * ve[1] / 2 + vu[i] * ve[2] / 2 for i in range(3))


def dxy(a, b):
    return math.hypot(a[0] - b[0], a[1] - b[1])


def start_frame(reads):
    """The start's frame (its place in the world, its facing) from the two boxes of FRAME_BY, or None while
    they are unread."""
    got = []
    for n, mid in FRAME_BY:
        b = box(reads, n)
        if b is None:
            return None
        got.append((centre(b), mid))
    (w1, m1), (w2, m2) = got
    fa = math.atan2(w2[1] - w1[1], w2[0] - w1[0]) - math.atan2(m2[1] - m1[1], m2[0] - m1[0])
    ca, sa = math.cos(fa), math.sin(fa)
    return (w1[0] - m1[0] * ca + m1[1] * sa, w1[1] - m1[0] * sa - m1[1] * ca, w1[2] - m1[2]), \
        math.atan2(sa, ca)


def step_ticks(text):
    """The script lines' ticks after the last line timed in seconds from the input's start (an absolute
    time with no unit), as (that line's seconds, ticks after it, whether every later line is in ticks)."""
    secs, ticks, plain = None, 0, True
    for raw in text.split("\n"):
        l = raw.split("#")[0].strip()
        if not l:
            continue
        w = l.split()[0]
        if re.match(r"^\d+(\.\d+)?$", w):
            secs, ticks, plain = float(w), 0, True
        elif re.match(r"^\+\d+t$", w):
            ticks += int(w[1:-1])
        elif secs is not None:
            plain = False
    return secs, ticks, plain


def look_part(text):
    """The script's look tests and what follows them, as (the line number, from 1, of its first look push timed
    in seconds, the lines from its last step in seconds on, that step at +0, and that push's second), or None where a
    script has no such push (or steps in seconds between). The lines the driver has added itself, from the first `now mark` on,
    are no part of it (the menus' presses, sent again, opened the pause screen)."""
    lines = text.split("\n")
    lines = lines[:lines.index("now mark")] if "now mark" in lines else lines
    steps = [(i, l.split("#")[0].split()) for i, l in enumerate(lines) if l.split("#")[0].strip()]
    timed = [(i, w) for i, w in steps if re.match(r"^\d+(\.\d+)?$", w[0])]
    looks = [i for i, w in timed if w[1:3] == ["stick", "right"]]
    if not looks or timed[-1][1][1:3] != ["stick", "left"] or timed[-1][0] < looks[-1]:
        return None
    i, w = timed[-1]
    return looks[0] + 1, ["+0 " + " ".join(w[1:])] + [l for j, l in enumerate(lines) if j > i and l.strip()], \
        float(dict(timed)[looks[0]][0])


def level5_ticks(text):
    """The ticks the script's own next-level steps take from its `level5 mark` line, or None without one."""
    total, on = 0, False
    for raw in text.split("\n"):
        l = raw.split("#")[0].strip()
        if l.startswith("level5"):
            on, total = True, 0
            continue
        m = re.match(r"^\+(\d+)t\s", l)
        if on and m:
            total += int(m.group(1))
    return total if on else None


class Driver(later.Later):
    """One run's driver. send(lines) appends lines to the run's followed script; script() gives its text
    so far; log(text) writes a line to the driver's log; held is the kept script's lines after its hand-over
    (run.py's cut), appended once the driver has done its part in the second level, or at once when it
    cannot."""

    # (what later.py needs of this file, which it cannot load itself)
    VOLUMES, STRUCTURE, SCENE = VOLUMES, STRUCTURE, SCENE
    WATCHED, BOXES = VOLUME_COUNT_WATCHED, BOX_FIELDS
    box_of, inside_of, flat, device_places = (staticmethod(f) for f in (box, inside, dxy, device_specs))
    middle_of, box_place, place_of, actor_places = (staticmethod(f) for f in (centre, box_spec, f3, actor_specs))
    OBJECTS = POOL

    def __init__(self, send, script, log, held=None, opts=None):
        self.send_lines, self.script, self.write = send, script, log
        self.held = list(held or [])
        self.made_line = None     # the followed script's last line the runtime has made (Beside)
        self.folder = None        # the run's folder (Beside), where a file named save-now asks for a save
        self.sampler = None       # link.py's sampler (Beside), whose interval sample_rate sets
        self.pid = None           # the run's process (Beside), whose threads' times slow_view reads
        self.o = dict(DEFAULTS)
        self.o.update(opts or {})
        self.s = {}
        self.look, self.look_held, self.now = None, (0.0, 0.0), 0.0
        self.sent = 0
        self.hints = dict(HINTS)
        if self.o.get("ways"):
            ways, avoid = read_ways(self.o["ways"])
            self.hints.update(ways)
            self.o["avoid"] = tuple(self.o["avoid"]) + tuple(a for a in avoid if a not in self.o["avoid"])

    # ---- small helpers

    @property
    def goals(self):
        if self.s.get("later"):
            return later.LEVELS[self.s["later"]]["goals"]
        return GOALS7 if self.s.get("seventh") else GOALS6 if self.s.get("sixth") else \
            GOALS5 if self.s.get("fifth") else GOALS4 if self.s.get("fourth") else GOALS

    def log(self, text):
        self.write("drive: " + text + "\n")

    def send(self, lines):
        if any("right-trigger" in l for l in lines):
            self.s["pulled_at"] = self.s.get("prev_tick") or 0
        if self.s.get("trigger") and "+0 drop" in lines and not any("right-trigger" in l for l in lines):
            # (the drop takes the release of a held trigger with it)
            i = lines.index("+0 drop") + 1
            lines, self.s["trigger"] = list(lines[:i]) + ["+0 up right-trigger"] + list(lines[i:]), False
        last = self.send_lines(self.from_now(lines) if self.pid is not None else lines)
        self.sent += len(lines)
        return last if isinstance(last, int) else None

    @staticmethod
    def from_now(lines):
        """The lines with a mark before them, so that their times count from now. The runtime reads the followed script
        every 50 ms, and of the lines it reads together only the first one's +TIME counts from that moment: the others
        count from the line before. Two batches of one sample were read so, and the second, though it began with a drop,
        waited for the first one's last hold: a walk of 66 ticks and then the aim with the trigger gave a trigger pulled
        66 ticks later, at nothing (port/runtime/gamepad_script.c, port_script_place). now is the
        moment a line is read, whatever stands before it."""
        return ["now mark"] + list(lines) if lines and lines[0].startswith("+") else lines

    def steps_made(self, seconds, steps):
        """The script's lines the runtime made since the last sample, as (line, its seconds since the game's input
        start-up): kept in the run's seconds. The two clocks' difference is the least a sample shows after a step, but
        for the twentieth part (a line can be made while the sample is taken)."""
        if not steps:
            return
        s = self.s
        late = s["clock"] = s.get("clock", [])[-199:] + [seconds - max(at for _, at in steps)]
        apart = s["apart"] = sorted(late)[len(late) // 20]
        made = s["made"] = {n: at for n, at in s.get("made", {}).items() if n > steps[-1][0] - 60}
        for line, at in steps:
            made.setdefault(line, at + apart)

    def frame(self, p):
        o, fa = self.s["origin"], self.s["fa"]
        dx, dy = p[0] - o[0], p[1] - o[1]
        return (dx * math.cos(-fa) - dy * math.sin(-fa), dx * math.sin(-fa) + dy * math.cos(-fa), p[2] - o[2])

    def unframe(self, q):
        o, fa = self.s["origin"], self.s["fa"]
        return (o[0] + q[0] * math.cos(fa) - q[1] * math.sin(fa), o[1] + q[0] * math.sin(fa) + q[1] * math.cos(fa))

    def rejoin(self, lines, pos, tick, goal, away):
        """Blocked before the way's next place with another place of its lines much nearer: on from that one, three
        times a goal (a run, back from the weapons south of the doorway before volume 41, pushed at a
        corner toward the place past the doorway, and then went on to later and later ones behind the same wall)."""
        s = self.s
        if any(w is None for w in lines) or s.setdefault("rejoins", {}).get(goal, 0) >= 3:
            return False
        bad = s.setdefault("rejoin_bad", [])
        bad.append(lines[s.get("hint_line", 0)][s["hint_i"]])       # (never back to a place given up before)
        at = [self.nearest_point(l, pos) for l in lines]
        far = [self.off_place(l[i], pos) + (100.0 if l[i] in bad else 0.0) for l, i in zip(lines, at)]
        n = far.index(min(far))
        if far[n] > away - 0.5 or n == s.get("hint_line", 0) and at[n] >= s["hint_i"]:
            return False                    # (a later place of the same line: the skips below do that)
        s["rejoins"][goal] = s["rejoins"].get(goal, 0) + 1
        self.log("t%d blocked before the known way's point %d at %s: on from point %d of its line %d, %.2f away" % (
            tick, s["hint_i"] + 1, self.where(pos), at[n] + 1, n + 1, far[n]))
        s["hint_line"], s["hint_i"], s["hint_fail"] = n, at[n], 0
        s.pop("hint_gain", None)
        return True

    def nearest_point(self, wps, pos):
        """The index of the way's place nearest pos, a place's height (its third number, if any) counting 4
        times its distance from the unit's. One marked "jump" is come to from the place before it only."""
        return min(range(len(wps)), key=lambda k: self.off_place(wps[k], pos) + (100.0 if len(wps[k]) > 3 else 0.0))

    def off_place(self, w, pos):
        """How far a way's place w is from pos: flat, and 4 times its height's distance from the unit's."""
        return dxy(pos, self.unframe(w)) + (4.0 * abs(self.frame(pos)[2] - w[2]) if len(w) > 2 else 0.0)

    def drops_to(self, wps, i, pos):
        """Whether a way's place i is the foot of a drop that is part of the way (steeper than a ramp), with the unit
        still above it."""
        return 0 < i < len(wps) and min(len(wps[i - 1]), len(wps[i])) > 2 and \
            min(self.frame(pos)[2], wps[i - 1][2]) - wps[i][2] >= 0.6 and \
            wps[i - 1][2] - wps[i][2] > 1.2 * dxy(wps[i - 1], wps[i])

    def off_side(self, wps, i, pos):
        """Whether the unit is more than 0.6 below the way's place i and more than 0.6 beside the line to it from the
        place before."""
        a, b, p = wps[i - 1], wps[i], self.frame(pos)
        long = math.hypot(b[0] - a[0], b[1] - a[1])
        if len(b) < 3 or b[2] - p[2] <= 0.6 or long < 0.1:
            return False
        return abs((b[0] - a[0]) * (p[1] - a[1]) - (b[1] - a[1]) * (p[0] - a[0])) / long > 0.6

    @staticmethod
    def arrived(wps, s):
        """How near a known way's place counts as come to: 0.45, but 0.15 for the place a jump begins at (where the
        run-up decides whether it is up), until eight short pushes have aimed at it."""
        i = s["hint_i"]
        return 0.15 if i + 1 < len(wps) and len(wps[i + 1]) > 3 and s.get("aims", 0) < 8 else 0.45

    def where(self, p):
        return "(%+.2f %+.2f z%+.2f)" % self.frame(p) if "origin" in self.s else "(world %.2f %.2f %.2f)" % p

    def push(self, pos, fw, target, ticks, tick, why, jump=False, pace=1.0):
        """One push of the move stick from pos toward target (world), ticks long; with jump, the jump button
        three ticks into it; "crouched", the crouch button too, held from 6 ticks later for 24 or until the push
        ends, which is then 6 ticks longer than the way there (the edge to be crossed holds the unit until its feet
        are over it). pace is how far the stick is pushed."""
        dx, dy = target[0] - pos[0], target[1] - pos[1]
        n = math.hypot(dx, dy)
        if n < 1e-6:
            return False
        dx, dy = dx / n, dy / n
        fn = math.hypot(fw[0], fw[1]) or 1.0
        fx, fy = fw[0] / fn, fw[1] / fn
        sy = dx * fx + dy * fy                 # forward part
        sx = -(dx * -fy + dy * fx)             # right part (left is the forward turned a quarter)
        ticks = max(24, ticks + 6) if jump == "crouched" else max(ticks, 12) if jump else ticks
        self.send(["+0 stick left %.3f %.3f" % (sx * pace, sy * pace)] + (
            ["+3t press a-button 4t", "+6t press left-thumb %dt" % max(24, ticks - 6),
             "+%dt stick left 0 0" % (ticks - 9)]
            if jump == "crouched" else
            ["+3t press a-button 4t", "+%dt stick left 0 0" % (ticks - 3)] if jump else
            ["+%dt stick left 0 0" % ticks]))
        self.s["pending"] = {"t0": tick, "n": ticks, "from": pos, "target": target, "why": why}
        if jump or pace < 1.0:
            self.s["pending"]["careful"] = True         # (nothing else is done with the sticks meanwhile)
        return True

    # ---- the search

    def cell_of(self, search, p):
        a, c = search["anchor"], self.o["cell"]
        return (int(math.floor((p[0] - a[0]) / c + 0.5)), int(math.floor((p[1] - a[1]) / c + 0.5)))

    def cell_mid(self, search, cell):
        a, c = search["anchor"], self.o["cell"]
        return (a[0] + cell[0] * c, a[1] + cell[1] * c)

    @staticmethod
    def floor_of(search, p):
        return int(math.floor((p[2] - search["anchor"][2]) / 1.0 + 0.5))

    def new_search(self, pos):
        search = {"anchor": pos, "shut": {}, "fails": {}, "visited": {}, "notgoal": set(), "forgot": 0,
                  "steps": 0, "failed": 0, "tries": {}, "avoid": set()}
        if "origin" in self.s:
            r = self.o["reach"]
            for ax, ay, rad in self.o["avoid"]:
                w = self.unframe((ax, ay))
                for ix in range(-r, r + 1):
                    for iy in range(-r, r + 1):
                        if dxy(self.cell_mid(search, (ix, iy)), w) <= rad:
                            search["avoid"].add((ix, iy))
        for n, b in self.s.get("kill") or ():
            # (a box that kills, and 0.4 round it, on the search's own floor)
            c, r = self.cell_of(search, centre(b)), int((b[4][0] + b[4][1]) / self.o["cell"]) + 2
            for ix in range(c[0] - r, c[0] + r + 1):
                for iy in range(c[1] - r, c[1] + r + 1):
                    m = self.cell_mid(search, (ix, iy))
                    loc = local((m[0], m[1], pos[2]), b)
                    if all(-0.4 <= loc[k] <= b[4][k] + 0.4 for k in range(3)):
                        search["avoid"].add((ix, iy))
        return search

    def goal_cells(self, search, b, z):
        """The cells whose middle is inside the box's footprint (by 0.5, or a quarter of its extent if less)."""
        ve = b[4]
        mx, my = min(0.5, ve[0] / 4), min(0.5, ve[1] / 4)
        got = set()
        c0 = self.cell_of(search, centre(b))
        r = int((ve[0] + ve[1]) / self.o["cell"]) + 2
        for ix in range(c0[0] - r, c0[0] + r + 1):
            for iy in range(c0[1] - r, c0[1] + r + 1):
                if abs(ix) > self.o["reach"] or abs(iy) > self.o["reach"]:
                    continue
                m = self.cell_mid(search, (ix, iy))
                loc = local((m[0], m[1], z), b)
                if mx <= loc[0] <= ve[0] - mx and my <= loc[1] <= ve[1] - my:
                    got.add((ix, iy))
        return got

    @staticmethod
    def solid(search, fl, c):
        if (c, fl) in search["visited"]:
            return False
        return search["fails"].get((c, fl), 0) >= 3

    def plan(self, search, fl, start, goals, explore_to=None):
        """Dijkstra over the cells not found shut on this floor (nor in an avoided place): the first step
        toward the nearest goal cell, or (with explore_to) toward the cell not stood in yet that is cheapest
        to reach and nearest that point."""
        shut = search["shut"].setdefault(fl, set())
        dist, prev, heap, best = {start: 0.0}, {}, [(0.0, start)], None
        reach = self.o["reach"]
        while heap:
            d, c = heapq.heappop(heap)
            if d > dist.get(c, 1e18):
                continue
            if explore_to is None:
                if c in goals and c != start:
                    best = c
                    break
            elif c != start and (c, fl) not in search["visited"]:
                m = self.cell_mid(search, c)
                score = math.hypot(m[0] - explore_to[0], m[1] - explore_to[1]) / self.o["cell"] + 0.2 * d + \
                    1.0 * search["fails"].get((c, fl), 0)
                if best is None or score < best[0]:
                    best = (score, c)
                continue                      # not planned through a cell never stood in
            for ax in (-1, 0, 1):
                for ay in (-1, 0, 1):
                    if not ax and not ay:
                        continue
                    nb = (c[0] + ax, c[1] + ay)
                    if abs(nb[0]) > reach or abs(nb[1]) > reach or frozenset((c, nb)) in shut:
                        continue
                    if nb in search["avoid"] and nb not in goals:
                        continue
                    if explore_to is None and self.solid(search, fl, nb):
                        continue              # (a search for another floor tries a cell from every side)
                    nd = d + (1.41 if ax and ay else 1.0) + 2.0 * search["fails"].get((nb, fl), 0)
                    if nd < dist.get(nb, 1e18):
                        dist[nb] = nd
                        prev[nb] = c
                        heapq.heappush(heap, (nd, nb))
        if explore_to is not None:
            best = best[1] if best else None
        if best is None:
            return None
        c = best
        while prev.get(c) != start:
            c = prev[c]
        return c

    def settle(self, pend, pos, b, tick):
        """Judges the push that has ended."""
        s = self.s
        moved = dxy(pos, pend["from"])
        want = dxy(pend["target"], pend["from"])
        # a box on another floor: a push that brought the unit nearer the box's height (a stair or a ramp)
        # is made again, the way the unit went
        s.pop("climb", None)
        if pend["why"] not in ("nudge", "away", "hint", "stand", "detour", "centre") and moved >= 0.3:
            h = local(pos, b)[2]
            dz = pos[2] - pend["from"][2]
            if (h < -0.3 and dz >= 0.15) or (h > b[4][2] + 0.3 and dz <= -0.15):
                s["climb"] = ((pos[0] - pend["from"][0]) / moved, (pos[1] - pend["from"][1]) / moved)
                self.log("t%d the push went %.2f %s toward the box's height: the same way again" % (
                    tick, abs(dz), "up" if dz > 0 else "down"))
        if pend["why"] == "straight":
            gain = dxy(pend["from"], centre(b)) - dxy(pos, centre(b))
            if not s.get("moved_once") and dxy(pos, s["origin"]) > 1.0:
                s["moved_once"] = True    # (the script's own steps moved it)
            if not s.get("moved_once"):
                # the first walks: a push that moves nothing is the level not letting the player move yet
                if moved < 0.3:
                    self.log("t%d the unit did not move (%.2f): no walk counted yet" % (tick, moved))
                    return
                s["moved_once"] = True
            s["straight_fail"] = 0 if gain >= 0.1 and moved >= 0.3 * min(want, 6.0) else \
                s.get("straight_fail", 0) + 1
            self.log("t%d straight walk ended at %s: moved %.2f, %.2f nearer (%d poor in a row)" % (
                tick, self.where(pos), moved, gain, s["straight_fail"]))
            return
        if pend["why"] in ("nudge", "away", "climb", "hint", "stand", "detour") or "search" not in s or \
                "cell" not in pend:
            self.log("t%d %s ended at %s: moved %.2f" % (tick, pend["why"], self.where(pos), moved))
            return
        search = s["search"]
        fl = pend["floor"]
        fromc, tgt = pend["cell"], pend["to"]
        now = self.cell_of(search, pos)
        nfl = self.floor_of(search, pos)
        search["steps"] += 1
        search["visited"][(now, nfl)] = search["visited"].get((now, nfl), 0) + 1
        key = (fromc, tgt, fl)
        if now == tgt:
            search["tries"].pop(key, None)
            verdict = "worked"
        elif now == fromc and moved >= max(0.1, 0.3 * want) and search["tries"].get(key, 0) < 3:
            search["tries"][key] = search["tries"].get(key, 0) + 1
            verdict = "short (try %d)" % search["tries"][key]
        elif self.o["jump"] and now == fromc and nfl == fl and not pend.get("jump") and \
                self.past(self.o["jump"]) and key not in search.setdefault("jumped", set()):
            # (past the goal the jump option names, a step that does not arrive is made once more with a jump
            # before its edge is shut: a rail, a crate or a ledge)
            search["jumped"].add(key)
            search["jump_next"] = (fromc, tgt, fl)
            verdict = "blocked: again with a jump"
        else:
            search["shut"].setdefault(fl, set()).add(frozenset((fromc, tgt)))
            search["fails"][(tgt, fl)] = search["fails"].get((tgt, fl), 0) + 1
            search["failed"] += 1
            verdict = "failed (%s)" % ("moved %.2f of %.2f" % (moved, want) if now == fromc else
                                       "came to cell %d,%d" % now)
        self.log("t%d step %d from cell %d,%d to %d,%d floor %d %s: now %s cell %d,%d floor %d" % (
            tick, search["steps"], fromc[0], fromc[1], tgt[0], tgt[1], fl, verdict, self.where(pos), now[0],
            now[1], nfl))

    def past(self, goal):
        """Whether the walk's goal now is the one named or one after it."""
        return self.s.get("fourth", False) or goal in GOALS and self.s.get("goal", -1) >= GOALS.index(goal)

    def approach(self, goal, b, pos, fw, tick, seconds, hints=None):
        """One sample's work toward standing inside the box b (trigger volume goal): True when the unit is
        inside (s["inside_since"] has the tick it came in); else judges the push that ended and makes the
        next."""
        s = self.s
        pend = s.get("pending")
        if inside(pos, b):
            if s.get("inside_since") is None:
                s["inside_since"] = tick
                if pend:
                    self.send(["+0 stick left 0 0"])
                    s.pop("pending", None)
                sr = s.get("search")
                self.log("%.1f s t%d: inside volume %s at %s%s" % (
                    seconds, tick, goal, self.where(pos),
                    " after %d steps, %d failed" % (sr["steps"], sr["failed"]) if sr else ""))
            return True
        if s.get("inside_since") is not None:
            self.log("t%d: out of volume %s again at %s" % (tick, goal, self.where(pos)))
        s["inside_since"] = None
        last = None
        if pend:
            # (a jump up to a landing is judged once it is over, 46 ticks from its start on the flat: a run
            # was taken for up 0.3 over the landing, in the air, and the next push took it off the jump)
            if tick < pend["t0"] + (max(50, pend["n"] + 10) if pend.get("up") else pend["n"] + 10):
                return False
            self.settle(pend, pos, b, tick)
            s.pop("pending", None)
            last = pend
        c = centre(b)
        if s.get("climb"):
            cx, cy = s["climb"]
            if self.push(pos, fw, (pos[0] + cx * 1.3, pos[1] + cy * 1.3), int(1.3 / SPEED) + 2, tick, "climb"):
                return False
        wps = (hints if hints is not None else self.hints).get(goal)
        lines = [wps]
        if wps and self.o["hints"] and hints is None and "search" in s and \
                not 0 <= tick - s["search"].setdefault("from", tick) <= 1200:
            # a way that runs have walked, given up for the search: after 1,200 ticks of it the way once more from
            # its nearest place, and the search goes on where it was when that fails too (a run, driven
            # off the stair to volume 17, searched the floors below it for 6,000 ticks)
            # (before the line is chosen: a run took the way itself again, behind a wall, and not the line 0.4 away)
            s["search_kept"] = s.pop("search")
            for k in ("hint_off", "hint_i", "hint_line", "hint_fail", "detours", "hint_skips", "hint_gain", "foot",
                      "hint_restarts", "straight_fail", "climb", "stood", "drops", "hint_shut"):
                s.pop(k, None)
            self.log("t%d %d steps of search and not in volume %s: the known way again" % (
                tick, s["search_kept"]["steps"], goal))
        if wps and hints is None and wps is HINTS.get(goal) and goal in LEADS:
            # the way itself, or another way onto it: the line with the place nearest the unit
            lines = [wps] + [list(lead) + list(wps[j:]) for lead, j in LEADS[goal]]
            near = [l[self.nearest_point(l, pos)] for l in lines]
            far = [self.off_place(w, pos) for w in near]
            best = near[far.index(min(far))]
            if "hint_i" in s and s.get("hint_line", len(lines)) < len(lines) and len(best) > 2 and \
                    len(near[s["hint_line"]]) > 2 and self.frame(pos)[2] < near[s["hint_line"]][2] - 1.2 and \
                    abs(self.frame(pos)[2] - best[2]) < 0.6:
                # fallen off the floor this line is on, and another line is on the floor the unit is on
                self.log("t%d fallen under the known way to volume %s at %s: by another line onto it" % (
                    tick, goal, self.where(pos)))
                del s["hint_i"]
            if "hint_i" not in s or s.get("hint_line", len(lines)) >= len(lines):
                s["hint_line"] = far.index(min(far))
            wps = lines[s["hint_line"]]
        if wps and self.o["hints"] and not s.get("hint_off") and "search" not in s:
            if "hint_i" not in s:
                s["hint_i"] = self.nearest_point(wps, pos)
                s["hint_fail"] = 0
                self.log("t%d the known way to volume %s, from its point %d of %d, at %s" % (
                    tick, goal, s["hint_i"] + 1, len(wps), self.where(pos)))
            if last and last["why"] == "hint" and not last.get("aim"):
                s["hint_fail"] = s["hint_fail"] + 1 if dxy(pos, last["from"]) < 0.3 else 0
            if s["hint_i"] < len(wps) and len(wps[s["hint_i"]]) > 3:
                w = wps[s["hint_i"]]
                if self.frame(pos)[2] > w[2] - 0.2 and dxy(pos, self.unframe(w)) < 2.5:
                    # up on what was to be jumped up to, or past it: on from the later place nearest the unit
                    rest = wps[s["hint_i"] + 1:]
                    s["hint_i"] += 1 + (self.nearest_point(rest, pos) if rest else 0)
                    s["hint_fail"] = 0
                    self.log("t%d up at %s: on from the known way's point %d" % (
                        tick, self.where(pos), s["hint_i"] + 1))
                elif last and last.get("up") and s["hint_i"]:
                    # not up: back to the place before it for another run at it, twelve times at most
                    s["ups"] = s.get("ups", 0) + 1
                    s["hint_i"], s["hint_fail"] = s["hint_i"] - 1, 0
                    if s["ups"] >= 12:
                        s["ups"], s["hint_fail"], s["detours"] = 0, 3, 2
            while s["hint_i"] < len(wps) and dxy(pos, self.unframe(wps[s["hint_i"]])) < self.arrived(wps, s) and (
                    len(wps[s["hint_i"]]) < 3 or abs(self.frame(pos)[2] - wps[s["hint_i"]][2]) < 0.6):
                s["hint_i"] += 1
                s["hint_fail"] = s["aims"] = 0
            if s.get("drops", 0) < 10 and self.drops_to(wps, s["hint_i"], pos) and \
                    dxy(pos, self.unframe(wps[s["hint_i"]])) < 0.45:
                # over the foot of a drop that is part of the way (steeper than a ramp): on to the edge by short, slow
                # pushes, not back (a run
                # went back from the one past volume 34 five times, 0.1 short of its edge, and gave the way
                # up; and at a full push of 0.7 it flew 1.8 on, over the ledge below, some 1.5 wide, and past that)
                if self.frame(pos)[2] < wps[s["hint_i"] - 1][2] - 0.2:
                    return False        # (in the air already: no more; one more push there put a run past the ledge)
                (x0, y0), (x1, y1) = (self.unframe(wps[k]) for k in (s["hint_i"] - 1, s["hint_i"]))
                far = max(math.hypot(x1 - x0, y1 - y0), 0.01)
                s["drops"] = s.get("drops", 0) + 1
                self.log("t%d over the known way's point %d, at the foot of a drop, at %s: slowly on to the edge" % (
                    tick, s["hint_i"] + 1, self.where(pos)))
                self.push(pos, fw, (pos[0] + 0.2 * (x1 - x0) / far, pos[1] + 0.2 * (y1 - y0) / far), 8, tick, "hint",
                          pace=0.5)
                s["pending"]["aim"] = True          # (a push this short counts as no failure)
                return False
            # (not the place of a jump's run-up with the unit beside it at its height, which is come to within 0.15:
            # that had counted here too, and took a run's four tries before its third jump. A way with a
            # jump in it has twelve: each fall from the landing takes one)
            if s["hint_i"] < len(wps) and len(wps[s["hint_i"]]) > 2 and \
                    dxy(pos, self.unframe(wps[s["hint_i"]])) < 0.45 and \
                    abs(self.frame(pos)[2] - wps[s["hint_i"]][2]) >= 0.6:
                if s.get("hint_restarts", 0) < (12 if any(len(w) > 3 for w in wps) else 4):
                    # under or over the next place (fallen off a walk): the way again from its nearest place
                    # at the unit's height
                    s["hint_restarts"] = s.get("hint_restarts", 0) + 1
                    s["hint_i"] = self.nearest_point(wps, pos)
                    s["hint_fail"] = 0
                    self.log("t%d under or over the known way's point at %s: the way again from its point %d" % (
                        tick, self.where(pos), s["hint_i"] + 1))
                else:
                    # (after four tries the way is given up for the search: runs
                    # pushed at such a place from under it for 800 ticks)
                    s["hint_fail"], s["detours"] = 3, 2
            if 0 < s["hint_i"] < len(wps) and s["hint_fail"] and s.get("foot", 0) < 4 and \
                    self.off_side(wps, s["hint_i"], pos):
                # beside a stair the unit has come off, its next place up there: back to the way's nearest place on
                # the unit's floor (a run pushed at the stair to volume 17 from below its side until the
                # way was given up, twice)
                at, s["foot"] = s["hint_i"] + 1, s.get("foot", 0) + 1
                s["hint_i"], s["hint_fail"] = self.nearest_point(wps[:s["hint_i"]], pos), 0
                self.log("t%d beside and below the known way's point %d at %s: again from its point %d" % (
                    tick, at, self.where(pos), s["hint_i"] + 1))
            if s["hint_i"] < len(wps) and hints is None:
                # pushes that move but bring the unit no nearer, back and forth between two spots, count no
                # failure (a run went 3,700 ticks between two places 0.58 apart: knocked off the low
                # platform before volume 13 to the floor beside it, it pushed at the way's first place, up on the
                # platform, where the later places are on that floor): after four, the way's later place nearest
                # the unit, three times a goal, then the way counts as blocked
                g, away = s.get("hint_gain"), dxy(pos, self.unframe(wps[s["hint_i"]]))
                if not g or g[:2] != [goal, s["hint_i"]] or away < g[2] - 0.2:
                    s["hint_gain"] = [goal, s["hint_i"], away, 0]
                elif last and last["why"] == "hint" and not last.get("aim"):
                    g[3] += 1
                    if g[3] >= 4:
                        skips = s.setdefault("hint_skips", {})
                        s.pop("hint_gain")
                        if self.rejoin(lines, pos, tick, goal, away):
                            return False
                        rest = wps[s["hint_i"] + 1:]
                        if rest and skips.get(goal, 0) < 3:
                            skips[goal] = skips.get(goal, 0) + 1
                            at, s["hint_fail"] = s["hint_i"] + 1, 0
                            s["hint_i"] = at + self.nearest_point(rest, pos)
                            self.log("t%d four pushes at the known way's point %d brought the unit no nearer than %.2f "
                                     "(at %s): on from its point %d" % (
                                         tick, at, g[2], self.where(pos), s["hint_i"] + 1))
                        else:
                            s["hint_fail"] = 3
            if goal == 13 and hints is None and wps is HINTS.get(13) and s["hint_i"] >= 2 and self.o["fire"] and \
                    not s.get("fired"):
                # on the low platform, in line with the breached door: the trigger held 150 ticks before the
                # step off the platform
                spot = self.unframe((23.57, 0.68))
                if s.get("fire_until") is None:
                    if dxy(pos, spot) > 0.3 and s.get("fire_walks", 0) < 2:
                        s["fire_walks"] = s.get("fire_walks", 0) + 1
                        self.push(pos, fw, spot, max(6, min(60, int(dxy(pos, spot) / SPEED) + 2)), tick, "hint")
                        return False
                    self.send(["+0 press right-trigger 150t"])
                    s["fire_until"] = tick + 175
                    self.log("t%d on the platform at %s, in line with the door: the trigger held 150 ticks" % (
                        tick, self.where(pos)))
                    return False
                if tick < s["fire_until"]:
                    return False
                s["fired"] = True
                self.log("t%d the trigger let go at %s" % (tick, self.where(pos)))
            if s["hint_i"] < len(wps) and s["hint_fail"] >= 3 and hints is None and self.rejoin(
                    lines, pos, tick, goal, dxy(pos, self.unframe(wps[s["hint_i"]]))):
                return False
            if s["hint_i"] < len(wps) and s["hint_fail"] >= 3 and self.in_shaft(pos) and s.get("detours", 0) < 6:
                # (nothing beside the floor here: no side step of 1.5 or 3.0 and no straight walk, but a short step that ends on
                # it, and the way again)
                s["detours"], s["hint_fail"] = s.get("detours", 0) + 1, 0
                w = self.unframe(wps[s["hint_i"]])
                on = math.atan2(w[1] - pos[1], w[0] - pos[0])
                for turn in ((90, -90, 180), (-90, 90, 180))[s["detours"] % 2]:
                    way = on + math.radians(turn)
                    if self.footing(pos, way, 0.9):
                        self.log("t%d the known way to volume %s blocked before its point %d at %s, over the shaft: a step %+d degrees" % (
                            tick, goal, s["hint_i"] + 1, self.where(pos), turn))
                        self.push(pos, fw, (pos[0] + 0.8 * math.cos(way), pos[1] + 0.8 * math.sin(way), pos[2]), 14, tick, "detour")
                        break
                return False
            if s["hint_i"] < len(wps) and s["hint_fail"] >= 3 and s.get("detours", 0) < 2:
                # blocked before a point (a run: something stood in the room beyond the door): a
                # side step 1.5 to the right of the way, then to its left, each followed by the way again
                s["detours"] = s.get("detours", 0) + 1
                s["hint_fail"] = 0
                w = self.unframe(wps[s["hint_i"]])
                d = dxy(pos, w) or 1.0
                ux, uy = (w[0] - pos[0]) / d, (w[1] - pos[1]) / d
                side = 1.5 if s["detours"] == 1 else -3.0
                t = (pos[0] + uy * side, pos[1] - ux * side)
                self.log("t%d the known way to volume %s blocked before its point %d at %s: a side step %s" % (
                    tick, goal, s["hint_i"] + 1, self.where(pos), "right" if side > 0 else "left"))
                self.push(pos, fw, t, max(6, int(abs(side) / SPEED) + 2), tick, "detour")
                return False
            if s["hint_i"] >= len(wps) or s["hint_fail"] >= 3:
                s["hint_off"] = True
                s["hint_shut"] = s["hint_i"] if s["hint_i"] < len(wps) else None
                self.log("t%d the known way to volume %s %s at %s" % (
                    tick, goal, "is walked to its end" if s["hint_i"] >= len(wps) else
                    "is blocked before its point %d" % (s["hint_i"] + 1), self.where(pos)))
            else:
                w = self.unframe(wps[s["hint_i"]])
                d = dxy(pos, w)
                if self.face(w, pos, fw, tick, len(wps[s["hint_i"]]) > 3):
                    return False
                self.log("t%d known way to volume %s: point %d of %d, %.2f away, from %s" % (
                    tick, goal, s["hint_i"] + 1, len(wps), d, self.where(pos)))
                # (toward a place with a height, a stair or a walk over a floor, pushes of 14 ticks at most,
                # each aimed again: runs drifted 0.4 to the side in a push of 30 ticks
                # down the stair's first flight and fell off it)
                # (a place marked "jump", a landing about 1.0 up, is jumped up to in one push, crouched in the air:
                # that reaches 1.3 and not 1.08, and leaves 10 to 33 ticks after the jump to cross the edge)
                jump = "crouched" if len(wps[s["hint_i"]]) > 3 else s["hint_fail"] > 0 and not self.brink(pos)
                # (on the top floor of the seventh level's core too, whose ways have no heights: its walks are 1.2 wide and tilt)
                # (not where a unit runs through under fire: pushes of 14 ticks stand still as long as they go, and three who
                # shoot had killed it half way up a ramp 3.5 long)
                most = 14 if len(wps[s["hint_i"]]) == 3 and goal not in UP7 or goal == "web" else 60
                if self.arrived(wps, s) < 0.45 and d < 0.6:
                    # (the last steps to a jump's run-up: short pushes, eight at most)
                    s["aims"] = s.get("aims", 0) + 1
                    if self.push(pos, fw, w, max(2, int(d / SPEED * 0.8 + 0.5)), tick, "hint"):
                        s["pending"]["aim"] = True
                        return False
                # (a push after one that moved nothing is made with a jump: the walk before volume 9 has a low
                # lip at (14.35, -2.7), and a run came over it only after 500 ticks of pushing)
                if self.drops_to(wps, s["hint_i"], pos) and d < 1.5 and not jump:
                    # (the last steps to the foot of a drop: at half the pace, to end 0.35 before it, where the slow
                    # pushes over the edge begin. A run, pushed from 0.65 away, went 0.88, over the ledge
                    # below volume 34 and past it)
                    if self.push(pos, fw, w, max(6, min(28, int((d - 0.35) / SPEED * 2.0))), tick, "hint", pace=0.5):
                        return False
                if self.push(pos, fw, w, max(6, min(most, int(d / SPEED) + 2)), tick, "hint", jump):
                    s["pending"]["up"] = jump == "crouched"
                    return False
        if "search" not in s:
            d = dxy(pos, c)
            if d < 0.5:
                s["straight_fail"] = 2      # at the box's middle and not inside: above or below it
            if s.get("straight_fail", 0) < 2:
                if self.face(c, pos, fw, tick):
                    return False
                ticks = max(6, min(90, int(min(d, 6.0) / SPEED) + 2))
                self.log("t%d straight walk from %s at volume %s's middle %s, %.2f away, %d ticks" % (
                    tick, self.where(pos), goal, self.where(c), d, ticks))
                self.push(pos, fw, c, ticks, tick, "straight")
                return False
            if wps and self.o["hints"] and hints is None and s.get("hint_shut") is not None and \
                    s.get("again", {}).get(goal, 0) < 2:
                # the way was given up as blocked, and the walk straight at the volume has ended too: a later place of
                # the way within 3.0, if there is one, before any search (a run, kept from the door before
                # volume 4 by a friend's body, searched 1.1 from the way's next place, and fell off the floor's edge)
                i = s["hint_shut"] + 1
                rest = wps[i:]
                k = i + self.nearest_point(rest, pos) if rest else 0
                if rest and self.off_place(wps[k], pos) < 3.0:
                    s.setdefault("again", {})[goal] = s.get("again", {}).get(goal, 0) + 1
                    s["hint_i"], s["hint_fail"], s["detours"], s["straight_fail"] = k, 0, 0, 0
                    s.pop("hint_off")
                    s["hint_shut"] = None
                    self.log("t%d no nearer to volume %s by a straight walk, at %s: the known way again, from its "
                             "point %d, %.2f away" % (tick, goal, self.where(pos), k + 1, dxy(pos, self.unframe(wps[k]))))
                    return False
            kept = s.pop("search_kept", None) or {}
            s["search"] = kept if kept.get("goal") == goal else self.new_search(pos)
            s["search"].update(goal=goal)
            s["search"].pop("from", None)
            self.log("%.1f s t%d: search for volume %s begins at %s, %.2f from its middle%s" % (
                seconds, tick, goal, self.where(pos), dxy(pos, c),
                ", %d cells avoided" % len(s["search"]["avoid"]) if s["search"]["avoid"] else ""))
        search = s["search"]
        fl = self.floor_of(search, pos)
        here = self.cell_of(search, pos)
        search["visited"].setdefault((here, fl), 0)
        again = search.pop("jump_next", None)
        if again and again[0] == here and again[2] == fl:
            m = self.cell_mid(search, again[1])
            if self.push(pos, fw, m, max(12, min(60, int(dxy(pos, m) / SPEED) + 2)), tick, "jump", True):
                s["pending"].update({"cell": here, "to": again[1], "floor": fl, "jump": True})
                return False
        goals = set(g for g in self.goal_cells(search, b, pos[2]) if (g, fl) not in search["notgoal"])
        if here in goals:
            # in the footprint by the cell's middle, not inside by the game's test: a nudge at the middle, once
            loc = local(pos, b)
            if not (0.0 <= loc[2] <= b[4][2]):
                for g in goals:
                    search["notgoal"].add((g, fl))
                self.log("t%d under or over volume %s on floor %d (height %.2f of %.2f): its cells here are no "
                         "place to get to" % (tick, goal, fl, loc[2], b[4][2]))
                goals = set()
            elif search.get("nudged") != (here, fl):
                search["nudged"] = (here, fl)
                self.push(pos, fw, c, max(6, int(min(dxy(pos, c), 1.5) / SPEED) + 2), tick, "nudge")
                return False
            else:
                search["notgoal"].add((here, fl))
                goals.discard(here)
        step = self.plan(search, fl, here, goals) if goals else None
        how = "plan"
        if step is None:
            step = self.plan(search, fl, here, set(), explore_to=c)
            how = "explore"
        if step is None:
            if search["forgot"] < 2:
                search["forgot"] += 1
                search["shut"], search["fails"], search["tries"] = {}, {}, {}
                self.log("t%d no way left: what was found shut is forgotten (%d)" % (tick, search["forgot"]))
            elif not s.get("stood"):
                s["stood"] = True
                self.log("%.1f s t%d: no way to volume %s; standing at %s" % (seconds, tick, goal, self.where(pos)))
            return False
        m = self.cell_mid(search, step)
        d = dxy(pos, m)
        if self.face(m, pos, fw, tick):
            return False
        if self.push(pos, fw, m, max(6, min(60, int(d / SPEED) + 2)), tick, how):
            s["pending"].update({"cell": here, "to": step, "floor": fl})
        return False

    # ---- the second level: the device test's box

    def sample_rate(self, tick):
        """The run's --sample interval, or fight_ticks of the game at its pace where that is longer (0.4 s at most), in
        a fight, for 150 ticks after a hit and while an enemy within 12 sees the unit: below 15 ticks a second the
        samples came 2 ticks apart, each of them a stop of the game, and told nothing new. Otherwise
        calm_ticks, a second at most (or the interval, when that is longer): a
        sample stops the game, and a walk needs few. (It is not a second: at 30 ticks a second a walk's
        pushes of 22 to 25 ticks came 35 to 37 apart, the unit standing until the next sample. A run walked
        out among eleven, a second between samples: its shield was full in one and gone in the next, before any fight
        had begun.)"""
        every = getattr(self.sampler, "every", None)
        if not every:
            return
        s = self.s
        own = s.setdefault("every", every)
        busy = (s.get("fight") or {}).get("on") or (tick or 0) - s.get("hit_at", -10000) in range(0, 151) or \
            (tick or 0) - s.get("tilt_at", -10000) in range(0, 31) or \
            (tick or 0) - s.get("seen_at", -10000) in range(0, 151)
        ticks, most = (self.o["fight_ticks"] if s.get("pace") else 0.0, 0.4) if busy else (self.o["calm_ticks"], 1.0)
        self.sampler.every = max(own, min(most, ticks / self.ticks_a_second()))

    def level2_looks(self, seconds, tick, scripts, pos, fw):
        """The look tests. The kept script pushes at 670 to 733 seconds of the run, and the first
        test begins at about the level's tick 525: a run at 0.6 to 2.5 ticks a second was at tick 377 when the
        last push had gone, and a quick one waits 7 minutes. So the script's pushes are dropped before the
        first is made, and each test is answered while the level's start-up thread (script 76) waits in it: up
        in script 61, down in 62, full for 4 and then 6 of the game's reads as the script has it, again after
        60 ticks; and the rest of the script goes on once the thread waits in script 69, the walk test. True
        while it has the look; not where the thread is unread."""
        s = self.s
        l2 = s["l2"]
        if l2["phase"] == "wait":
            part = look_part(self.script())
            if part is None or self.made_line is None or not (scripts and scripts[1]):
                return False
            # (with the menus by their screens the driver's own lines, after the script's in the file, have been made long
            # before: there the push's second says whether it is still to come)
            if self.made_line >= part[0] and not (self.o["menus"] and seconds < part[2] - 2.0):
                return False
            l2.update(phase="looks", rest_lines=part[1], looks=0, looks_from=tick)
            self.send(["+0 drop"])
            self.log("%.1f s t%d: the script's look pushes (from its line %d) are dropped: the look tests are "
                     "answered as they come" % (seconds, tick, part[0]))
        frames = [fr for th in scripts[1] if th[2] == 76 for fr in th[5]] if scripts and scripts[1] else []
        inner = next((fr[1] for fr in frames if fr and fr[0] == "script"), None)
        waits = False
        for fr in frames:
            if fr and fr[0] == "script":
                break
            waits = waits or (fr[0] == "function" and fr[1] == 21)
        late = tick - l2["looks_from"] > 6000
        if (inner == 69 and waits) or late:
            timed = "\n".join(["0 " + l2["rest_lines"][0].split(" ", 1)[1]] + l2["rest_lines"][1:])
            l2.update(phase="wait", looked=True, secs=seconds, rest=pos, ticks=step_ticks(timed)[1])
            # (the facing read at the level's first sample had not settled: 137 degrees off in a run, and with it the ways
            # after volume 5, which are in this frame)
            s["origin"], s["fa"] = pos, math.atan2(fw[1], fw[0])
            self.log("%.1f s t%d: %s after %d look pushes: the script goes on" % (
                seconds, tick, "no walk test in 6,000 ticks" if late else "the walk test waits", l2["looks"]))
            self.send(l2["rest_lines"])
            return True
        if inner in (61, 62) and waits and (l2.get("look_in") != inner or tick >= l2.get("look_at", 0) + 60):
            l2["looks"] += 1
            l2["look_in"], l2["look_at"] = inner, tick
            self.log("%.1f s t%d: look test in script %d: a full push %s" % (
                seconds, tick, inner, "up" if inner == 61 else "down"))
            self.send(["+0 stick right 0 %d" % (1 if inner == 61 else -1),
                       "+%dt stick right 0 0" % (8 if l2["looks"] == 1 else 12)])
        return True

    def level2(self, seconds, tick, reads, pos, fw, scripts=None):
        """The kept script's steps run up to its hand-over (run.py's cut); once they are made (their ticks
        after the walk test's step, which is seen as the unit's first move from its start) and the unit is
        still, walks at volume 5's middle until the unit is inside within 0.25 of it, then the held lines."""
        s = self.s
        l2 = s.get("l2")
        if l2 is None:
            secs, ticks, plain = step_ticks(self.script())
            l2 = s["l2"] = {"phase": "wait", "rest": pos, "secs": secs, "ticks": ticks, "plain": plain,
                            "walks": 0}
            s["origin"], s["fa"] = pos, math.atan2(fw[1], fw[0])
            self.log("%.1f s t%d: the second level (7 volumes); its start frame taken at world %.2f %.2f %.2f; "
                     "the held lines (%d) wait for the script's steps: %s ticks after its step at %s s%s" % (
                         seconds, tick, pos[0], pos[1], pos[2], len(self.held), ticks, secs,
                         "" if plain else " (and later steps not in ticks)"))
            if not self.held:
                l2["phase"] = "done"
            elif not self.o["level2"] or secs is None:
                self.give_back(tick, "the driver's part is off" if not self.o["level2"] else "no step in seconds")
            return
        if l2["phase"] == "done":
            return
        if l2["phase"] == "looks" or l2["phase"] == "wait" and self.o["looks"] and "moved_at" not in l2 and \
                not l2.get("looked"):
            if self.level2_looks(seconds, tick, scripts, pos, fw):
                return
        if l2["phase"] in ("wait0", "walk0"):
            self.level2_lift(seconds, tick, reads, pos, fw)
            return
        if l2["phase"] in ("wait3", "walk3"):
            self.level2_above(seconds, tick, reads, pos, fw)
            return
        if l2["phase"] == "wait":
            last = l2.get("last")
            l2["last"] = pos
            if "moved_at" not in l2:
                if seconds < l2["secs"] - 30:
                    # the frame and the rest from the last sample before the step (the facing read at the level's
                    # first sample may not have settled yet)
                    l2["rest"] = pos
                    s["origin"], s["fa"] = pos, math.atan2(fw[1], fw[0])
                elif dxy(pos, l2["rest"]) >= 0.3:
                    l2["moved_at"] = tick
                    self.log("%.1f s t%d: the unit's first move from its rest (%.2f): the script's step at %s s" % (
                        seconds, tick, dxy(pos, l2["rest"]), l2["secs"]))
                return
            due = l2["moved_at"] + l2["ticks"] + 20
            if tick < due or last is None or dxy(pos, last) > 0.05:
                return
            b = box(reads, 5)
            if b is None:
                self.give_back(tick, "volume 5 unread")
                return
            l2["phase"] = "walk"
            self.log("%.1f s t%d: the script's steps are made; volume 5 is %.2f from the unit at %s (inside: %s)" % (
                seconds, tick, dxy(pos, centre(b)), self.where(pos), inside(pos, b)))
        b = box(reads, 5)
        if b is None:
            self.give_back(tick, "volume 5 unread")
            return
        pend = s.get("pending")
        if pend and tick < pend["t0"] + pend["n"] + 8:
            return
        if pend:
            s.pop("pending", None)
            self.log("t%d %s ended at %s: moved %.2f" % (tick, pend["why"], self.where(pos), dxy(pos, pend["from"])))
        if l2["phase"] == "walk":
            # at the box's middle (flat): volume 5 lies across the console's face, which runs through its
            # middle, so a walk at the middle ends against the console inside the box; no push
            # forward after it (along the face the stick's forward part slides the unit out of the box)
            c = centre(b)
            d = dxy(pos, c)
            if inside(pos, b) and d <= 0.25:
                self.give_back(tick, "inside volume 5 at %s, %.2f from its middle, after %d walks" % (
                    self.where(pos), d, l2["walks"]))
            elif l2["walks"] >= 24:
                self.give_back(tick, "%s volume 5 after %d walks (at %s, %.2f from its middle)" % (
                    "inside" if inside(pos, b) else "not inside", l2["walks"], self.where(pos), d))
            else:
                l2["walks"] += 1
                # a walk that something stopped short of the box (a run stood 0.62 from the middle for
                # ten pushes) goes back and round by the places another run came in by, one push at each
                if pend and dxy(pos, pend["from"]) < 0.05 and not inside(pos, b):
                    l2["round"] = [self.unframe(q) for q in CONTROL_ROUND]
                if l2.get("round"):
                    c = l2["round"].pop(0)
                    d = dxy(pos, c)
                self.push(pos, fw, c, max(2, min(40, int(d / SPEED * 0.8 + 0.5))), tick, "volume 5")

    def level2_lift(self, seconds, tick, reads, pos, fw):
        """After the lines given back at volume 5 are made (the runtime's own count of the lines it has made;
        without it, the unit still for five samples once the level's start-up thread is in script 72), or
        20 ticks into script 72 with some left (those are dropped: the device test they are for is over): the
        way into volume 0 (HINTS2, then the walk and search), a stand of 30 ticks inside, then the next held
        lines (the wait for the lift and the level above)."""
        s = self.s
        l2 = s["l2"]
        if l2["phase"] == "wait0":
            last = l2.get("last0")
            l2["last0"] = pos
            l2["still"] = l2["still"] + 1 if last is not None and dxy(pos, last) <= 0.05 else 0
            if s.get("l2_script") == 72 and not l2.get("dropped"):
                # the device test is passed: the presses still to come are for nothing (runs stood
                # 3,000 to 3,500 ticks at the console for them)
                l2["at72"] = l2.get("at72") or tick
                if tick - l2["at72"] >= 20 and (self.made_line is None or self.made_line < l2["until_line"]):
                    l2["dropped"] = tick
                    self.send(["+0 drop", "+0 stick left 0 0", "+0 stick right 0 0"])
            if l2.get("dropped"):
                why = "script 72: the rest of them dropped"
            elif self.made_line is not None:
                if self.made_line < l2["until_line"]:
                    return
                why = "the runtime made line %d of %d" % (self.made_line, l2["until_line"])
            elif s.get("l2_script") == 72 and l2["still"] >= 5:
                why = "script 72 and the unit still for five samples"
            else:
                return
            if l2["still"] < 1:
                return
            l2["phase"] = "walk0"
            for k in ("pending", "search", "inside_since", "straight_fail", "stood", "climb", "hint_i",
                      "hint_fail", "hint_off", "detours"):
                s.pop(k, None)
            s["moved_once"] = True
            b = box(reads, 0)
            self.log("%.1f s t%d: the lines given back are made (%s); volume 0 is %s from the unit at %s" % (
                seconds, tick, why, "%.2f" % dxy(pos, centre(b)) if b else "unread", self.where(pos)))
            if b is None:
                self.give_back(tick, "volume 0 unread")
            return
        b = box(reads, 0)
        if b is None:
            self.give_back(tick, "volume 0 unread")
            return
        if self.approach(0, b, pos, fw, tick, seconds, HINTS2):
            # on to the box's middle (three runs stood at its near edge, and the lift's top then
            # left them 0.2 short of volume 3), then 30 ticks still
            pend = s.get("pending")
            if pend and tick < pend["t0"] + pend["n"] + 8:
                return
            s.pop("pending", None)
            c = centre(b)
            if dxy(pos, c) > 0.35 and l2.get("centre0", 0) < 3:
                l2["centre0"] = l2.get("centre0", 0) + 1
                self.push(pos, fw, c, max(2, min(30, int(dxy(pos, c) / SPEED * 0.8 + 0.5))), tick, "centre")
                s["inside_since"] = tick
                return
            if tick - s["inside_since"] >= 30:
                for k in ("pending", "search", "inside_since", "straight_fail", "stood", "climb", "hint_i",
                          "hint_fail", "hint_off", "detours"):
                    s.pop(k, None)
                l2["z0"] = pos[2]
                self.give_back(tick, "inside volume 0 at %s, %.2f from its middle" % (self.where(pos), dxy(pos, c)))
        elif l2.get("walk0_from") is None:
            l2["walk0_from"] = tick
        elif tick - l2["walk0_from"] > 6000:
            self.give_back(tick, "not inside volume 0 after 6,000 ticks (at %s)" % self.where(pos))

    def level2_above(self, seconds, tick, reads, pos, fw):
        """Once the lift is up (the unit 3.5 or more above where it stood in volume 0, and still): the way
        back off its top into volume 3 (HINTS2), 40 ticks still inside, then the rest of the held lines."""
        s = self.s
        l2 = s["l2"]
        if l2["phase"] == "wait3":
            last = l2.get("last0")
            l2["last0"] = pos
            l2["still"] = l2["still"] + 1 if last is not None and dxy(pos, last) <= 0.05 and \
                abs(pos[2] - last[2]) <= 0.02 else 0
            z0 = l2.get("z0", pos[2])
            if pos[2] < z0 + 3.5 or l2["still"] < 2:
                if l2.get("wait3_from") is None:
                    l2["wait3_from"] = tick
                elif tick - l2["wait3_from"] > 6000:
                    self.give_back(tick, "no lift 6,000 ticks after volume 0 (at %s)" % self.where(pos))
                return
            l2["phase"] = "walk3"
            for k in ("pending", "search", "inside_since", "straight_fail", "stood", "climb", "hint_i",
                      "hint_fail", "hint_off", "detours"):
                s.pop(k, None)
            b = box(reads, 3)
            self.log("%.1f s t%d: the lift is up (%.2f above volume 0's stand); volume 3 is %s from the unit at %s" % (
                seconds, tick, pos[2] - z0, "%.2f" % dxy(pos, centre(b)) if b else "unread", self.where(pos)))
            if b is None:
                self.give_back(tick, "volume 3 unread")
            return
        b = box(reads, 3)
        if b is None:
            self.give_back(tick, "volume 3 unread")
            return
        # three runs were inside for a few ticks only (the box's floor is about where the unit
        # stands), yet the game counted it and the car went; the unit carried 5 or more from the box's
        # middle on the level above means the ride has begun
        if l2.get("seen3") and pos[2] >= l2.get("z0", pos[2]) + 3.5 and dxy(pos, centre(b)) >= 5.0:
            for k in ("pending", "search", "inside_since", "straight_fail", "stood", "climb", "hint_i",
                      "hint_fail", "hint_off", "detours"):
                s.pop(k, None)
            self.give_back(tick, "carried %.1f from volume 3: the ride has begun (at %s)" % (
                dxy(pos, centre(b)), self.where(pos)))
            return
        if inside(pos, b):
            l2["seen3"] = True
        if self.approach(3, b, pos, fw, tick, seconds, HINTS2):
            if tick - s["inside_since"] >= 40:
                for k in ("pending", "search", "inside_since", "straight_fail", "stood", "climb", "hint_i",
                          "hint_fail", "hint_off", "detours"):
                    s.pop(k, None)
                self.give_back(tick, "inside volume 3 at %s" % self.where(pos))
        elif l2.get("walk3_from") is None:
            l2["walk3_from"] = tick
        elif tick - l2["walk3_from"] > 6000:
            self.give_back(tick, "not inside volume 3 after 6,000 ticks (at %s)" % self.where(pos))

    def level2_trace(self, seconds, tick, scripts, pos):
        """After the hand-back: the script the level's start-up thread (script 76) is in (70 the device test,
        72 the wait for the lift, 73 the level above) when it changes, and the unit's place every 100 ticks."""
        s = self.s
        if s.get("l2", {}).get("phase") in (None, "wait", "walk") or "origin" not in s:
            return
        try:
            for th in (scripts[1] if scripts else None) or ():
                if th[2] == 76:
                    inner = [fr[1] for fr in th[5] if fr and fr[0] == "script"]
                    now = inner[0] if inner else None
                    if s.get("l2_script", "?") != now:
                        s["l2_script"] = now
                        self.log("%.1f s t%d: the start-up thread in script %s at %s" % (
                            seconds, tick, now, self.where(pos)))
        except (TypeError, IndexError):
            pass
        if tick - s.get("l2_traced", -1000) >= 100:
            s["l2_traced"] = tick
            self.log("t%d at %s" % (tick, self.where(pos)))

    def next_part(self):
        """(the lines of the held part to give back now, the hand-over that follows them or None)."""
        lines, after = [], None
        for i, l in enumerate(self.held):
            if l.strip().startswith("# drive: hand over"):
                after = l.strip()
                self.held = self.held[i + 1:]
                return lines, after
            lines.append(l)
        self.held = []
        return lines, None

    def give_back(self, tick, why):
        lines, after = self.next_part()
        if lines:
            self.send(lines)
        l2 = self.s.setdefault("l2", {})
        m = re.search(r"hand over volume (\d+)", after or "")
        self.log("t%d the held lines (%d) given back to the script: %s%s" % (
            tick, len(lines), why, "; the next hand-over: volume %s" % m.group(1) if m else ""))
        if m and m.group(1) in ("0", "3") and self.o["level2"]:
            l2["phase"] = "wait" + m.group(1)
            l2["until_line"] = self.script().count("\n")
            l2["still"], l2["last0"] = 0, None
        elif after:
            self.give_back(tick, "a hand-over the driver does not know (%s)" % after)
        else:
            l2["phase"] = "done"

    # ---- each sample

    def sample(self, seconds, game_time, reads, scripts=None):
        """One sample: seconds of the run, the game's tick (or None), {watch place: value} and link.py's
        script threads ((game time, threads) or None)."""
        s = self.s
        self.sample_rate(game_time)
        pos, fw = f3(reads.get(PLACE)), f3(reads.get(FACING))
        s["seat"] = self.seated(reads)
        if s["seat"]:
            pos = s["seat"]["place"]        # (a seated unit's own place is one in its vehicle)
        count = reads.get(VOLUMES)
        if seconds - s.get("last_log", -1e9) >= 30:
            s["last_log"] = seconds
            self.log("%.1f s tick %s volumes %s pos %s goal %s; the runtime's last line made %s of %d%s" % (
                seconds, game_time, count, "(%.2f %.2f %.2f)" % pos if pos else "-",
                self.goals[s["goal"]] if "goal" in s else "-", self.made_line, self.script().count("\n"), self.held_still()))
        if not self.pass_film(seconds, reads) and self.o["menus"] and not s.get("menus_done"):
            self.menus(seconds, game_time, reads)
        if self.o["menus"].startswith("shared") and reads.get(GAME_STATE) == CAMPAIGN_STATE:
            other = self.beside_me()
            other.look(seconds, game_time, reads, pos, plays=not self.scene_plays(reads),
                       close=not s.get("search") and not 0 <= (game_time or 0) - s.get("needs_room", -1000) < 60 or
                       bool(s.get("both_now")) or "goal" in s and self.goals[s["goal"]] in FOR_BOTH,
                       into=s.get("both_now"), car=s["seat"] and dict(s["seat"], seats=self.seats_for_players(reads)), turn=self.turn_other)
            if s["last_log"] == seconds:
                self.log("%.1f s: %s" % (seconds, other.words()))
        d = reads.get(DIFFICULTY)
        if isinstance(d, int) and game_time is not None and s.get("difficulty") != d & 0xffff:
            s["difficulty"] = d & 0xffff
            self.log("%.1f s tick %s: the game's difficulty reads %d (0 easy, 1 normal, 2 heroic, 3 legendary)" % (
                seconds, game_time, d & 0xffff))
        c = reads.get(CHECKPOINT)
        if isinstance(c, int) and game_time is not None and s.get("checkpoint") != c:
            if "checkpoint" in s and 0 < c <= game_time:
                self.log("%.1f s tick %s: the game's checkpoint is of tick %d%s" % (
                    seconds, game_time, c, " at " + self.where(pos) if pos else ""))
            s["checkpoint"] = c
        self.first_scenes(seconds, game_time, count, pos)
        if count == 7 and pos is not None and fw is not None and game_time is not None:
            self.level2(seconds, game_time, reads, pos, fw, scripts)
            self.level2_trace(seconds, game_time, scripts, pos)
        elif s.get("l2") and s["l2"].get("phase") != "done" and isinstance(count, int) and count > 7:
            # every part still held goes back at once
            o, self.o = self.o, dict(self.o, level2=0)
            self.give_back(game_time or 0, "the second level is over")
            self.o = o
        # the next level is the one with more than 40 trigger volumes; its play begins when its game time
        # goes back (the opening scene's end)
        prev_tick = s.get("prev_tick")
        s["prev_tick"] = game_time
        if s.get("saving") and self.saving(seconds, game_time, prev_tick, count, pos):
            return
        if not isinstance(count, int) or count <= 40:
            s["gone"] = s.get("gone", 0) + 1
            if s.get("lvl") is not None and s["gone"] >= 3 and isinstance(count, int):
                self.log("%.1f s: the level is gone (volumes %s)" % (seconds, count))
                s["lvl"] = None
                s.pop("play", None)
            return
        s["gone"] = 0
        if "play" in s and self.goals[s["goal"]] == "end4":
            # (the fourth level is played: what is loaded after it is only told to the log, and its closing scene skipped)
            last = s.get("after4")
            if last is None or last[0] != count or None not in (game_time, last[1]) and game_time < last[1] - 50:
                self.log("%.1f s: after the fourth level: volumes %s, tick %s (%s before)" % (
                    seconds, count, game_time, "-" if last is None else "volumes %s, tick %s" % tuple(last)))
            s["after4"] = [count, game_time if game_time is not None else last and last[1]]
            if count == VOLUMES5 and last is not None and last[0] == count and None not in (pos, game_time, last[1]):
                # (its opening scene is some 2,000 ticks long, the unit away from its start; then the ticks begin again)
                if game_time < last[1] - 50 or game_time > 2400 or dxy(self.frame(pos), GOAL5_START) < 3.0 and game_time > 60:
                    self.begin4(seconds, game_time, pos, GOALS5[0], "after the fourth (tick %d before)" % last[1])
                    return
            over = s["passed"][-1][1] if s.get("passed") else None
            if self.o["skip"] and count == VOLUMES4 and None not in (game_time, over) and \
                    over + 300 <= game_time < over + 9000 and not 0 <= game_time - s.get("skipped4", -10000) < 150:
                if "skipped4" not in s:
                    self.log("%.1f s t%d: the closing scene: the A button, every 150 ticks" % (seconds, game_time))
                s["skipped4"] = game_time
                self.send(["+0 press a-button 4t"])
            return
        if "play" in s and self.goals[s["goal"]] == "boss7" and count not in (0, VOLUMES7):
            self.passed(seconds, game_time if game_time is not None else 0, pos or (0.0, 0.0, 0.0), "the seventh level is over: another one is loaded")
        if count in later.LEVELS:
            self.later_sample(seconds, game_time, reads, scripts, pos, fw)
            return
        if "play" in s and self.goals[s["goal"]] in ("end5", "end6", "end7"):
            # (the fifth level is played, for the first time: the same; and so after the sixth)
            level, own = {"end5": ("fifth", VOLUMES5), "end6": ("sixth", VOLUMES6), "end7": ("seventh", VOLUMES7)}[self.goals[s["goal"]]]
            last, over = s.get("after5"), s["passed"][-1][1] if s.get("passed") else None
            if last is None or last[0] != count or None not in (game_time, last[1]) and game_time < last[1] - 50:
                self.log("%.1f s: after the %s level: volumes %s, tick %s (%s before)%s" % (
                    seconds, level, count, game_time, "-" if last is None else "volumes %s, tick %s" % tuple(last),
                    "; the unit at (world %.2f %.2f %.2f)" % pos if pos else ""))
            s["after5"] = [count, game_time if game_time is not None else last and last[1]]
            if level == "fifth" and count == VOLUMES6 and self.opening6(seconds, game_time, pos):
                self.begin4(seconds, game_time, pos, GOALS6[0], "after the fifth")
                return
            if level == "sixth" and count == VOLUMES7 and self.opening7(game_time, pos):
                self.begin4(seconds, game_time, pos, GOALS7[0], "after the sixth")
                return
            if self.o["skip"] and count == own and None not in (game_time, over) and \
                    over + 300 <= game_time < over + 9000 and not 0 <= game_time - s.get("skipped5", -10000) < 150:
                if "skipped5" not in s:
                    self.log("%.1f s t%d: the closing scene: the A button, every 150 ticks" % (seconds, game_time))
                s["skipped5"] = game_time
                self.send(["+0 press a-button 4t"])
            return
        if "play" in s and self.goals[s["goal"]] == "end":
            # (the level is played: its closing scene and what is loaded after it are only watched. Without this the
            # next level's ticks, which begin again at 0, would read as a set back to this level's start)
            seen = s.setdefault("after", [count, game_time])
            if count != seen[0] or (game_time is not None and seen[1] is not None and game_time < seen[1] - 50):
                self.log("%.1f s: after the level's end: %d volumes (were %d), tick %s (was %s)" % (
                    seconds, count, seen[0], game_time, seen[1]))
            if count == VOLUMES4 == seen[0] and pos is not None and game_time is not None and \
                    seen[1] is not None and game_time < seen[1] - 50 < 5000 and dxy(pos, START4) < 3.0:
                # (the fourth level's opening scene, some 2,200 ticks long, is over: its first tick read well under
                # the third level's 50,000 and more)
                self.begin4(seconds, game_time, pos, GOALS4[0], "the opening scene is over (tick %d)" % seen[1])
                return
            if count == VOLUMES4 == seen[0] and pos is not None and None not in (game_time, seen[1]) and \
                    (400 if "skipped" in s else 2400) <= seen[1] < game_time < 9000 and dxy(pos, START4) < 3.0:
                # (after a closing scene that was skipped the fourth level has no opening scene, and its tick does not go
                # back: a run stood in play from tick 362 on until this was here)
                self.begin4(seconds, game_time, pos, GOALS4[0], "no opening scene, tick %d" % game_time)
                return
            s["after"] = [count, game_time if game_time is not None else seen[1]]
            # (the closing scene takes 5,223 ticks to its end, and the A button skips it)
            over = s["passed"][-1][1] if s.get("passed") else None
            if self.o["skip"] and count == 52 and None not in (game_time, over) and \
                    over + 300 <= game_time < over + 6000 and not 0 <= game_time - s.get("skipped", -10000) < 150:
                if "skipped" not in s:
                    self.log("%.1f s t%d: the closing scene: the A button, every 150 ticks" % (seconds, game_time))
                s["skipped"] = game_time
                self.send(["+0 press a-button 4t"])
            ask = os.path.join(self.folder, "save-now") if self.folder else None
            if ask and pos is not None and "origin" in s and os.path.exists(ask):
                os.remove(ask)
                self.save(seconds, game_time or 0, pos)
            return
        if s.get("lvl") is None:
            s["lvl"], s["lvl_tick"] = seconds, game_time
            self.log("%.1f s: the next level is loaded (tick %s)" % (seconds, game_time))
            return
        if game_time is None:
            return
        if "play" not in s and self.o["resume"] != -1:
            # a run from a kept save: the play goes on where it was once the ticks run on from the save's and
            # the unit is there, with the goals before the option's counted as passed
            if self.o["resume"] == GOALS6[0]:   # (the level's start: from the level list, or its first save)
                if count == VOLUMES6 and self.opening6(seconds, game_time, pos):
                    self.begin4(seconds, game_time, pos, GOALS6[0], "from the level's start")
                return
            if self.o["resume"] == GOALS7[0]:
                if count == VOLUMES7 and self.opening7(game_time, pos):
                    self.begin4(seconds, game_time, pos, GOALS7[0], "from the level's start")
                return
            if pos is None or prev_tick is None or not 200 < prev_tick < game_time < prev_tick + 300:
                return
            if self.o["resume"] == GOALS5[0] and game_time <= 2400 and \
                    dxy(pos, [a + b for a, b in zip(START4, SCENE5)]) < 1.5:
                return      # (the opening scene, the unit 6 from the start: its end was then a set back)
            if (self.o["resume"], count) in [(g, n) for goals, n in ((GOALS4, VOLUMES4), (GOALS5, VOLUMES5), (GOALS6, VOLUMES6),
                                                                      (GOALS7, VOLUMES7)) for g in goals]:
                self.begin4(seconds, game_time, pos, self.o["resume"], "from a kept save")
                return
            got = start_frame(reads)
            if got is None or self.o["resume"] not in GOALS:
                return
            s["play"], s["max_tick"], s["goal"] = seconds, game_time, GOALS.index(self.o["resume"])
            s["passed"] = [(g, 0) for g in GOALS[:s["goal"]]]
            s["fixed"], s["fa_settled"], s["goals15"] = None, True, True
            s["origin"], s["fa"] = got
            for k in ("pending", "search", "inside_since", "straight_fail", "stood", "trail", "trail_full"):
                s.pop(k, None)
            s["moved_once"] = True
            self.log("%.1f s: the play begins (tick %d) from a kept save, at goal %s; the start's frame from two "
                     "boxes; the unit at %s" % (seconds, game_time, self.goals[s["goal"]], self.where(pos)))
            return
        if "play" not in s:
            if prev_tick is not None and game_time < prev_tick - 50 and (s.get("lvl_tick") or 0) > 1000:
                # the new level's volumes were read while the tick was still the level before's (over 5,000; a
                # level just loaded reads 0 to 27): this drop is the opening scene's start, not its end (a run of
                # a run took it for the play, and its frame, taken in the scene, missed the start's facing)
                self.log("%.1f s: the tick goes from %d to %d as the opening scene begins" % (
                    seconds, prev_tick, game_time))
                s["lvl_tick"] = game_time
                return
            # (skipped in its first ticks, the scene leaves a tick that has gone back by less than that, or none that a look a second
            # apart can tell from one that went on: then the play is on once the A button was pressed and no scene has played since)
            if s.get("skip_of") != count or s.get("scene_seen") is None or self.scene_plays(reads):
                s["scene_seen"], s["scene_looks"] = seconds, 0
            else:
                s["scene_looks"] += 1
            over = seconds - s["scene_seen"] >= SCENE_OVER and s["scene_looks"] >= 3
            if prev_tick is not None and (game_time < prev_tick - 50 and seconds > s["lvl"] + 1 or over):
                s["play"] = seconds
                s["max_tick"] = game_time
                s["goal"] = 0
                s["passed"] = []
                s["fixed"] = level5_ticks(self.script())
                for k in ("pending", "search", "inside_since", "straight_fail", "stood", "origin", "moved_once",
                          "trail", "trail_full"):
                    s.pop(k, None)
                self.log("%.1f s: the play begins (tick %d, was %d); the script's own steps take %s ticks" % (
                    seconds, game_time, prev_tick, s["fixed"]))
            return
        s["fw_seen"] = fw
        self.play(seconds, game_time, reads, scripts, pos, fw)
        if pos is not None and fw is not None and "origin" in s and not s.get("seat") and not s.get("board") and \
                game_time >= self.o["start_tick"] and \
                s.get("max_tick") == game_time and not s.get("was_passive"):
            self.moving(game_time, pos)

    def first_scenes(self, seconds, tick, count, pos):
        """The A button through the first level, which is one scene of 5,732 ticks, and through the third's opening scene, some
        5,900 ticks long: every 150 ticks, until the level after it or its play begins. Only with the menus by their
        screens, whose presses are over by then; a timed script has its own spare ones."""
        s = self.s
        if not (self.o["skip"] and self.o["menus"]) or pos is None or tick is None or tick < 60 or "play" in s or self.o["resume"] != -1:
            return
        if count == 0 and s.get("menus_done") or count == VOLUMES3 and s.get("lvl") is not None and \
                seconds > s["lvl"] + 2:
            if not 0 <= tick - s.get("skipped1", -10000) < 150:
                if s.get("skip_of") != count:
                    self.log("%.1f s t%d: the %s: the A button, every 150 ticks" % (
                        seconds, tick, "third level's opening scene" if count else "first level's scene"))
                s["skipped1"], s["skip_of"] = tick, count
                self.send(["+0 press a-button 4t"])

    def held_still(self):
        """The words for how long link.py's sampler has held the game still since the last status line: a stretch that is slow
        because of the samples is then not read as the game's own."""
        held = getattr(getattr(self, "sampler", None), "held", None)
        if held is None:
            return ""
        # (a level's beginning clears what the driver keeps: its first status line has no stretch to tell of)
        since, self.s["held_told"] = self.s.get("held_told", len(held)), len(held)
        new = held[since:]
        return "; held still by %d samples for %.2f s, the longest %.2f" % (len(new), sum(new), max(new)) if new else ""

    def seats_for_players(self, reads):
        """How many seats of its own a player may take in the vehicle the unit sits in, or None where they are not read. (A gun on it is
        a thing of its own, with one more.)"""
        n, at = (reads.get(w) for w in RIDE_ROOM[1:])
        raw = self.memory(at & 0xffffffff, SEAT_SIZE * n) if isinstance(n, int) and isinstance(at, int) and 0 < n <= 64 else None
        return None if raw is None else sum(not struct.unpack_from("<I", raw, SEAT_SIZE * i)[0] & SEAT_CLOSED for i in range(n))

    def turn_other(self, side, up):
        """A push of the second gamepad's look stick by the game's own rule, as (its line, its ticks): so many degrees to the side and up."""
        if self.look is None:
            return "+0 pad 2 stick right %.2f 0" % math.copysign(0.5, -side), max(1, min(12, int(abs(side) / 3.0)))
        pace = self.ticks_a_second()
        _, seconds = self.look.push(side, up, 4.0 / pace)
        ticks = max(1, int(math.ceil(seconds * pace - 0.05)))
        v = [math.copysign(self.look.deflection(k, abs(e), ticks / pace), e) if abs(e) > 0.05 else 0.0 for k, e in enumerate((side, up))]
        return "+0 pad 2 stick right %.3f %.3f" % self.look.stick(-v[0], v[1]), ticks

    def both(self, seconds, tick, reads, pos):
        """In a campaign for two, whether the first one stands in a volume in which a script waits for both: until the second has been in
        it as well for some ticks, once a volume, and not for longer than BOTH_MOST (its script may be over)."""
        s, other = self.s, getattr(self, "other", None)
        s["both_now"] = None
        if other is None or not self.o["menus"].startswith("shared") or other.sits is not None:
            return False
        thousand = later.LEVELS[s["later"]]["thousand"] if s.get("later") else 4000 if s.get("seventh") else 3000 if s.get("sixth") else \
            FIFTH if s.get("fifth") else FOURTH if s.get("fourth") else 0
        for goal in FOR_BOTH:
            if goal // 1000 * 1000 != thousand:
                continue
            b, seen = box(reads, goal - thousand), s.setdefault("both_seen", {})
            w = seen.get(goal)
            if b is None or not inside(pos, b) or w and w["over"] and w["since"] <= tick:
                continue
            if not w or w["since"] > tick:
                w = seen[goal] = {"since": tick, "in": None, "over": False}
                self.log("%.1f s t%d: in volume %d, where a script waits for both: the second player is %s" % (
                    seconds, tick, goal - thousand, "without a unit" if other.own is None else "%.1f away" % math.dist(other.own, pos)))
            if other.own is None or not inside(other.own, b):
                w["in"] = None
            elif w["in"] is None or w["in"] > tick:
                w["in"] = tick
            w["over"] = w["in"] is not None and tick - w["in"] >= BOTH_FOR or tick - w["since"] >= BOTH_MOST
            if w["over"]:
                self.log("%.1f s t%d: volume %d, %s after %d ticks" % (
                    seconds, tick, goal - thousand, "both in it" if w["in"] is not None else "not waited in any longer", tick - w["since"]))
                continue
            s["both_now"] = b
            return True
        return False

    def beside_me(self):
        """The second player of a campaign for two (second.py). It lives beside what a level's beginning clears."""
        if getattr(self, "other", None) is None:
            self.other = second.Second(self.send, self.log)
        return self.other

    def pass_film(self, seconds, reads):
        """True while a film plays in front of the screens: no menu press is made then, and a button of the driver's own
        ends it where the game takes one. A screen under it counts as up from the film's end."""
        s, film = self.s, read_film(reads)
        was = s.get("film")
        if film is None:
            if was:
                self.log("%.1f s: the film is over after %.1f s%s" % (
                    seconds, seconds - was["since"], ", %d presses to end it" % was["presses"] if was["presses"] else ""))
                s["film"] = None
                s.setdefault("films", []).append((was["since"], seconds))
                s.get("menu", {}).update(since=seconds, at=-1e9, row_at=-1e9)
            return False
        if not was or was["how"] != film:
            was = s["film"] = {"since": was["since"] if was else seconds, "how": film, "at": -1e9, "presses": was["presses"] if was else 0}
            self.log("%.1f s: a film plays and %s" % (seconds, "a button may end it" if film == "may end" else "no button ends it"))
        # (only on the way through the menus: the film at the campaign's end is the player's to watch, and takes no button)
        # (one at a time, as in the menus: what the game has not read yet would land on the screens behind the film)
        read = self.made_line is None or was.get("line") is None or self.made_line >= was["line"] or seconds - was["at"] >= MENU_LOST
        if film == "may end" and self.o["menus"] and not s.get("menus_done") and seconds - was["at"] >= FILM_AGAIN and read:
            was["at"], was["presses"] = seconds, was["presses"] + 1
            was["line"] = self.send(["+0 tap x-button"])
        return True

    def menus(self, seconds, tick, reads):
        """One look at the menus on the way to a level (the menus option): the press of the screen in front once it is up, its
        list's focus on the row wanted first, one step at a time. (A run made all of its script's 14 presses at
        their seconds and no level loaded; presses were lost to a busy machine's profile list the same way.)"""
        s, (way, _, level) = self.s, self.o["menus"].partition(":")
        if way.startswith("shared"):
            self.menus_shared(seconds, tick, reads, level, way == "shared-kept")
            return
        m = s.setdefault("menu", {"screen": None, "since": seconds, "at": -1e9, "tries": 0, "row_at": -1e9, "presses": 0})
        state = reads.get(GAME_STATE)
        if state == CAMPAIGN_STATE and m["presses"]:
            s["menus_done"] = True
            self.log("%.1f s: the campaign is on after %d presses by their screens" % (seconds, m["presses"]))
            return
        front = next((i for i in range(len(MENU_WINDOWS)) if isinstance(reads.get(MENU_READS[2 * i]), int)), None)
        screen = None if front is None else reads[MENU_READS[2 * front]] & 0xffffffff
        if screen != m["screen"]:
            m.update(screen=screen, since=seconds, at=-1e9, tries=0, row_at=-1e9, steps=0)
        name, button, rows = MENUS.get(screen, (None, None, None))
        past = way != "new" and screen == 0xa7
        if past:
            button, m["late"] = "b-button", True
        if not self.menu_taken(m, seconds, tick):
            return
        shown = 20.0 if screen == 0xd1 else MENU_LATE if screen == 0xa and m.get("late") else MENU_SHOWN
        if name is None or state != MENU_STATE or seconds - m["since"] < shown or \
                screen == 0x9 and (tick or 0) < MENU_TITLE or seconds - m["at"] < MENU_AGAIN or seconds - m["row_at"] < 1.0:
            return
        want = (MENU_LEVELS.index(level) if level else None) if rows == "difficulty" else rows and rows[MENU_WAYS.index(way)]
        row = self.menu_row(reads.get(MENU_READS[2 * front + 1])) if want is not None else None
        if want is not None and row != want and m["steps"] < 12 and not (row is None and seconds - m["since"] < 8.0):
            m["steps"], m["row_at"] = m["steps"] + 1 if row is not None else 12, seconds
            if row is not None or want and screen == 0xa:       # (no row read: the profile list's one step down all the same)
                m["line"] = self.send(["+0 tap %s" % ("dpad-down" if row is None or row < want else "dpad-up")])
            return
        if row is None and want is not None and m["steps"] < 12:
            return
        m["at"], m["tries"], m["presses"] = seconds, m["tries"] + 1, m["presses"] + 1
        self.log("%.1f s: %s (screen 0x%x, row %s): %s%s%s" % (
            seconds, name, screen, row, button, "" if m["tries"] == 1 else ", again (%d)" % m["tries"],
            ", back: the press made a new profile" if past else ""))
        m["line"] = self.send(["+0 tap %s" % button])       # (a tap: one press, however slow a frame is)

    def menus_shared(self, seconds, tick, reads, level, kept=False):
        """The same for SHARED: the steps in their order. A step is made when its screen is in front, and is over when another screen is
        there, or the focus on another widget; one whose screen has gone already is left out."""
        s, order = self.s, shared_row(self.o["resume"])
        steps = [k for k in SHARED if (level or not str(k[3]).startswith("difficulty")) and (order is not None or not str(k[3]).startswith("level"))]
        if kept:
            steps = [k[:3] + (1,) if k[0] == 0xa else k for k in steps if k[0] not in (0xa7, 0x26)]
        m = s.setdefault("menu", {"front": None, "since": seconds, "at": -1e9, "row_at": -1e9, "presses": 0, "step": 0, "made_on": None, "moves": 0})
        state = reads.get(GAME_STATE)
        if state == CAMPAIGN_STATE and m["presses"]:
            s["menus_done"] = True
            self.log("%.1f s: the campaign for two is on after %d presses by their screens" % (seconds, m["presses"]))
            return
        front = next((i for i in range(len(MENU_WINDOWS)) if isinstance(reads.get(MENU_READS[2 * i]), int)), None)
        screen = None if front is None else reads[MENU_READS[2 * front]] & 0xffffffff
        focus = None if front is None else reads.get(MENU_READS[2 * front + 1])
        if screen != m["front"]:
            m.update(front=screen, since=seconds, row_at=-1e9, moves=0)
        if not self.menu_taken(m, seconds, tick):
            return
        if m["made_on"] is not None and m["step"] < len(steps):
            was, button = m["made_on"], steps[m["step"]][2]
            if was[0] != screen or button.startswith("dpad") and was[1] != focus:
                m.update(step=m["step"] + 1, made_on=None, at=-1e9)
        if state == MENU_STATE and screen in MENUS and all(screen != step[0] for step in SHARED):
            # (a dialog, or what else MENUS knows: the online sign-in, where the program has one)
            if seconds - m["since"] >= MENU_SHOWN and seconds - m["row_at"] >= MENU_AGAIN:
                name, button, _ = MENUS[screen]
                m["row_at"] = seconds
                self.log("%.1f s: %s (screen 0x%x): %s" % (seconds, name, screen, button))
                m["line"] = self.send(["+0 tap %s" % button])
            return
        # (a screen that is a step further on: what should have led to it did, unseen; the lobby and the lists come more than once)
        k = m["step"]
        if m["made_on"] is None and k < len(steps) and steps[k][0] != screen and seconds - m["since"] >= MENU_SHOWN:
            k = next((i for i in range(k, len(steps)) if steps[i][0] == screen), k)
        if screen is None or state != MENU_STATE or k >= len(steps) or steps[k][0] != screen or seconds - m["since"] < MENU_SHOWN or \
                screen == 0x9 and (tick or 0) < MENU_TITLE or seconds - m["row_at"] < 1.0 or \
                seconds - m["at"] < (MENU_COUNT if k == len(steps) - 1 else MENU_AGAIN):
            return
        m["step"] = k
        _, pad, button, want = steps[k]
        want = {"difficulty 1": 1, "difficulty": MENU_LEVELS.index(level) if level and screen == 0xc else None, "level 0": 0,
                "level": order if screen == 0xb else None}.get(want, want)
        word, row = "pad 2 " if pad == 2 else "", self.menu_row(focus) if want is not None else None
        if want is not None and row != want and m["moves"] < 12:
            if row is not None:
                m["moves"], m["row_at"] = m["moves"] + 1, seconds
                m["line"] = self.send(["+0 %stap %s" % (word, "dpad-down" if row < want else "dpad-up")])
                return
            if seconds - m["since"] < 8.0:
                return
        again = m["made_on"] is not None
        m.update(at=seconds, presses=m["presses"] + 1, made_on=(screen, focus))
        name = SHARED_NAMES.get(screen) or MENUS[screen][0]
        self.log("%.1f s: %s (screen 0x%x, row %s): gamepad %d, %s%s" % (seconds, name, screen, row, pad, button, ", again" if again else ""))
        m["line"] = self.send(["+0 %stap %s" % (word, button)])

    def menu_taken(self, m, seconds, tick):
        """Whether the last press the menus sent has been read by the game and its answer can be seen: the runtime has made
        its line, and the game's tick was then seen to change twice (one whole pass of the main loop) or went on by MENU_PASS.
        At 2.6 s a frame a tap a second was sent all the same: ten lines waited, and the late ones moved the next screen's
        focus under its press. A press waited for longer than MENU_LOST counts as taken."""
        if m.get("line") is None or self.made_line is None:
            return True
        if self.made_line < m["line"]:
            m.setdefault("waits", seconds)
            if seconds - m["waits"] < MENU_LOST:
                return False
        elif "made" not in m:
            m["made"], m["seen"] = (tick, tick), 0
            if m["at"] > -1e9:
                m["at"] = seconds       # (the time to the same press again counts from here)
            return tick is None
        elif tick is not None and m["made"][0] is not None:
            first, last = m["made"]
            m["seen"] += tick != last
            m["made"] = (first, tick)
            if m["seen"] < 2 and 0 <= tick - first < MENU_PASS:
                return False
        for k in ("line", "made", "seen", "waits"):
            m.pop(k, None)
        return True

    def menu_row(self, widget):
        """The row of a list the focus is on: the focused widget, or the first one over it that is a list's item (type 2 at
        +4, its parent at +0x10, its row in the low half of +0x70)."""
        for _ in range(8):
            raw = self.memory(widget, 0x74) if isinstance(widget, int) and widget else None
            if raw is None:
                return None
            sort, over, datum = (struct.unpack_from("<I", raw, o)[0] for o in (0x4, 0x10, 0x70))
            if sort == 2:
                return None if datum == 0xffffffff else datum & 0xffff
            widget = over
        return None

    def begin4(self, seconds, tick, pos, goal, why):
        """The fourth level's play from goal on, or that of the one after it: what was kept of the last level's
        walk goes, but for what the look pushes taught."""
        s, goals = self.s, next(g for g in (GOALS7, GOALS6, GOALS5, GOALS4) if goal in g or g is GOALS4)
        tower = goals is GOALS6 or goals is GOALS7      # (the seventh level counts as the sixth, but for what is said of it)
        fight = dict((k, v) for k, v in (s.get("fight") or {}).items() if k in ("rate", "sign"))
        for k in list(s):
            if k not in ("difficulty", "last_log", "prev_tick", "every", "lvl", "lvl_tick", "gone", "l2", "pace"):
                del s[k]
        s.update({"fourth": True, "fifth": goals is GOALS5, "sixth": tower, "seventh": goals is GOALS7,
                  "fight": fight, "play": seconds, "max_tick": tick,
                  "goal": goals.index(goal), "passed": [(g, 0) for g in goals[:goals.index(goal)]], "fixed": None, "fa_settled": True,
                  "goals15": True, "moved_once": True, "origin": START6 if tower else START4, "fa": 0.0})
        self.send(["+0 stick left 0 0", "+0 stick right 0 0"])
        self.log("%.1f s: the %s level's play begins (tick %d), %s, at goal %s; the unit at %s" % (
            seconds, "seventh" if goals is GOALS7 else "sixth" if goals is GOALS6 else
            "fifth" if goals is GOALS5 else "fourth", tick, why, goal, self.where(pos)))

    def opening6(self, seconds, tick, pos):
        """Whether the sixth level's play is on: the unit at its start. The A button every 150 ticks through the two scenes
        before it, in which it is 160 away."""
        s = self.s
        if pos is None or tick is None:
            return False
        if dxy(pos, GOAL6_START) < 1.5:
            return tick >= 10
        if self.o["skip"] and tick >= 60 and not 0 <= tick - s.get("skipped6", -10000) < 150:
            if "skipped6" not in s:
                self.log("%.1f s t%d: the sixth level's opening scenes: the A button, every 150 ticks" % (seconds, tick))
            s["skipped6"] = tick
            self.send(["+0 press a-button 4t"])
        return False

    @staticmethod
    def opening7(tick, pos):
        """Whether the seventh level's play is on: the unit behind the landing's door, where its opening scene (some 730 ticks,
        the unit 7.3 away) puts it."""
        return pos is not None and tick is not None and tick >= 10 and dxy(pos, GOAL7_START) < 1.0

    def brink(self, pos):
        """Whether the unit is on the top floor of the seventh level's core or on the landing under it, where a jump at what
        blocks a step carries it over the edge (one run's did, 1.2 past the landing's inner side)."""
        return bool(self.s.get("seventh")) and (91.0 < self.swung(pos, True)[2] < 95.0 or
                                                11.0 < pos[2] < 15.8 and abs(pos[0]) < 15.0 and -13.0 < pos[1] < 16.5)

    def in_shaft(self, pos):
        """Whether the unit is on the seventh level's lift or on the bridge from its foot, with nothing beside them, or on another
        such floor (brink)."""
        x, y, z = self.frame(pos)
        return self.brink(pos) or bool(self.s.get("seventh")) and any(x0 <= x <= x1 and y0 <= y <= y1 and z + START6[2] >= low for
                                                   (x0, x1, y0, y1, low), _ in NARROW7)

    def plate(self, tick, pos):
        """Whether the unit is on the seventh level's lift, kept in s["plate7"]. The way it came by is no way back once it is:
        the lift goes with or without it, and a run stepped after it into the shaft, its shield just full again. The same on the
        floor of the hall under the ledge, 2.0 up: a run went back to the ledge's foot with no shield and stood there."""
        s, at = self.s, self.frame(pos)
        on = "goal" in s and self.goals[s["goal"]] == "lift7" and abs(at[0]) <= 5.6 and 77.0 <= at[1] <= 86.9
        if on and not s.get("plate7"):
            self.log("t%d on the lift at %s: the trail before it dropped" % (tick, self.where(pos)))
            for k in ("retreat", "hunted"):
                s.pop(k, None)
            s["trail"], s["trail_full"] = [], []
            self.reset_walk()
        s["plate7"] = on
        low = (bool(s.get("seventh")) and at[2] + START6[2] < (21.7 if s.get("floor7") else 20.6) and
               abs(at[0]) <= 7.6 and 43.0 <= at[1] <= 69.0)
        if low and not s.get("floor7"):
            self.log("t%d on the hall's floor at %s: the trail before it dropped" % (tick, self.where(pos)))
            s.pop("retreat", None)
            s["trail"], s["trail_full"] = [], []
        s["floor7"] = low

    def named(self, tick, reads, names):
        """The level's own objects of those script object numbers, {number: {handle, place, body, proof}}: the place of an object's
        first node, which is in the world whatever it hangs on, what is left of its body, and whether nothing harms it now (bit 7
        of its flags at +0x10a, src/damage.cpp; scripts set and clear it). The pool is gone through every 60 ticks, and what
        was found is read at each call."""
        k, pool = self.s.setdefault("named", {}), reads.get(POOL)
        if not isinstance(pool, int):
            return {}
        if not 0 <= tick - k.get("tick", tick + 1) < 60 or k.get("of") != names:
            heads, at = self.memory(pool, 12 * POOL_SIZE), {}
            for i in range(POOL_SIZE if heads else 0):
                salt, _, _, _, a = struct.unpack_from("<HBBII", heads, 12 * i)       # (a hung object's flag 1 is clear)
                raw = self.memory(a + 0xac, 2) if salt and a else None
                if raw and struct.unpack("<h", raw)[0] in names:
                    at[struct.unpack("<h", raw)[0]] = (salt << 16 | i, a)
            k.update(tick=tick, of=names, at=at)
        got = {}
        for n, (handle, a) in k["at"].items():
            raw = self.memory(a, 0x118)
            if not raw or struct.unpack_from("<h", raw, 0xac)[0] != n:
                continue
            body = self.memory(a + struct.unpack_from("<h", raw, 0x116)[0], 0x34)
            place = struct.unpack_from("<3f", body, 0x28) if body else struct.unpack_from("<3f", raw, 0x64)
            got[n] = {"handle": handle, "place": place, "body": struct.unpack_from("<4f", raw, 0xe4)[2], "proof": bool(raw[0x10a] & 0x80)}
            if n in FLOOR7 and not (n == FLOOR7[1] and FLOOR7[0] in k["at"]):
                node = self.memory(a + struct.unpack_from("<h", raw, 0x116)[0] + 0x34, 0x34)        # (its second node, the one that moves)
                if node:
                    m = struct.unpack("<13f", node)
                    self.s["hung7"] = (m[1:4], m[4:7], m[7:10]), m[10:]
        return got

    def swung(self, p, still=False):
        """A place of the still top floor, where it is now; with still, a place in the world as it was on the still floor. The
        floor swings with each part cut: with two cut it lies 3.7 to the side and 10 degrees over, and a run that kept to the still
        floor's ways walked off it nine times in a row."""
        if "hung7" not in self.s:
            return tuple(p)
        axes, now = self.s["hung7"]
        if still:
            d = [a - b for a, b in zip(p, now)]
            return tuple(HANG7[i] + sum(a * b for a, b in zip(axes[i], d)) for i in range(3))
        d = [a - b for a, b in zip(p, HANG7)]
        return tuple(now[i] + sum(d[k] * axes[k][i] for k in range(3)) for i in range(3))

    def web(self, pos, to):
        """The way over the top floor's lines (WEB7) from the place of theirs nearest pos to the one nearest to, both in the world."""
        links = {}
        for line in WEB7:
            for a, b in zip(line, line[1:]):
                links.setdefault(a, set()).add(b)
                links.setdefault(b, set()).add(a)
        near = lambda p: min(links, key=lambda q: dxy(q, p) + 3.0 * abs(q[2] - p[2]))
        start, goal = near(pos), near(to)
        heap, prev, dist = [(0.0, start)], {}, {start: 0.0}
        while heap:
            d, a = heapq.heappop(heap)
            if a == goal:
                break
            for b in links[a]:
                if d + math.dist(a, b) < dist.get(b, 1e9):
                    dist[b], prev[b] = d + math.dist(a, b), a
                    heapq.heappush(heap, (dist[b], b))
        way = [goal]
        while way[-1] != start:
            way.append(prev[way[-1]])
        return way[::-1]

    def walk_web(self, name, place, near, seconds, tick, pos, fw):
        """The walk over the top floor to within near of a place. True once it is there."""
        w, here = self.s.get("web"), self.swung(pos, True)
        if w is None or w["name"] != name or not 0 <= tick - w["t0"] < 1500 or min(dxy(here, p) for p in w["way"]) > 3.5:
            self.reset_walk()
            w = self.s["web"] = {"name": name, "t0": tick, "way": self.web(here, self.swung(place, True))}
            self.log("t%d by %d places of the top floor to %s at %s, from %s" % (tick, len(w["way"]), name, self.where(place), self.where(pos)))
        if dxy(pos, place) <= near:
            return True
        # (the way where the floor has swung to by now, and without heights: a unit on a ramp that has tilted was taken to be
        # under its way, and began it again and again for 600 ticks)
        x, y, z = place
        self.approach("web", ((1.0, 0.0, 0.0), (0.0, 1.0, 0.0), (0.0, 0.0, 1.0), (x - 0.7 * near, y - 0.7 * near, min(z, pos[2]) - 3.0),
                              (1.4 * near, 1.4 * near, 8.0)), pos, fw, tick, seconds, {"web": [self.swung(p)[:2] for p in w["way"]]})
        return False

    def cut7(self, seconds, tick, reads, pos, fw):
        """At the top of the core's lift: the three parts the great machine hangs by, one after the other, each cut with a blade
        at its mark, while the script lets them be harmed (global 30, or none cut yet)."""
        s, g = self.s, self.s.get("globals") or {}
        if g.get(3):
            self.passed(seconds, tick, pos, "the three parts are cut (global 3)")
            return
        if pos[2] < 91.0 or (s.get("dev", {}).get(372) or 0.0) < 0.94:
            self.rest(fw, tick)
            return
        found = self.named(tick, reads, ALL7)
        left = dict((n, found[m]["place"] if m in found else found[n]["place"]) for n, m in PARTS7.items()
                    if n in found and found[n]["body"] > 0.0)
        for n in sorted(set(found) - set(FLOOR7)):
            was, now = s.setdefault("parts7", {}).get(n), found[n]
            if was is None or abs(was[1] - now["body"]) > 0.001 or math.dist(was[0], now["place"]) > 1.0:
                s["parts7"][n] = (now["place"], now["body"])
                self.log("t%d object %d at %s, body %.3f, %.1f from the unit" % (tick, n, self.where(now["place"]), now["body"],
                                                                                 math.dist(now["place"], pos)))
        blade, held = reads.get(BLADE_TYPE), reads.get(HELD)
        slots = [i for i in range(4) if isinstance(blade, int) and reads.get(magazine_specs(i)[0]) == blade]
        if not slots:
            self.take_blade(seconds, tick, pos, fw)
            return
        if self.strike7(tick, pos, fw, isinstance(held, int) and held & 0xff in slots):
            return
        if not left:
            self.rest(fw, tick)
            return
        n = s.get("part7")
        if n not in left:
            ways = dict((n, self.web(self.swung(pos, True), self.swung(at, True))) for n, at in left.items())
            n = s["part7"] = min(ways, key=lambda n: sum(math.dist(a, b) for a, b in zip(ways[n], ways[n][1:])))
            s.pop("web", None)
        if not self.walk_web("part %d" % n, left[n], 1.3, seconds, tick, pos, fw):
            return
        s["cutting"] = tick
        if found[n]["proof"] or g.get(36) and not g.get(30):         # (the machine swings, and nothing harms its parts)
            self.rest(fw, tick)
            return
        if isinstance(held, int) and held & 0xff not in slots:
            if tick - s.get("swapped", -1000) >= 60:
                s["swapped"] = tick
                self.send(["+0 press y-button 4t"])
            return
        if self.look_to(left[n], pos, fw, tick, 10.0) or 0 <= tick - s.get("cut_at", -1000) < 40:
            return
        s["cut_at"], k = tick, s.get("cuts", 0)
        s["cuts"] = k + 1
        self.log("t%d a blow at part %d with the %s, %.1f off and %.1f up, its body %.3f" % (
            tick, n, "trigger" if k % 2 == 0 else "button", dxy(left[n], pos), left[n][2] - pos[2], found[n]["body"]))
        self.send(["+0 press %s 6t" % ("right-trigger" if k % 2 == 0 else "b-button")])

    def strike7(self, tick, pos, fw, ready):
        """On the top floor with a blade: at the nearest enemy within STRIKE7 that stands on the unit's own level the unit turns
        and strikes. None that flies, nor one on another level: the blow carries the unit to its mark, over whatever is
        between. True while there is one."""
        s = self.s
        near = [(math.dist(a[3], pos), a) for a in s.get("actors") or () if self.enemy(a[2]) and abs(a[3][2] - pos[2]) <= 0.6]
        d, a = min(near, key=lambda x: x[0]) if near else (1e9, None)
        if d > STRIKE7:
            s.pop("strike7", None)
            return False
        s["cutting"] = tick                         # (the blade stays in hand)
        if "strike7" not in s:
            s["strike7"] = tick
            self.reset_walk()
            self.send(["+0 drop", "+0 stick left 0 0", "+0 stick right 0 0"])
        if not ready:
            if tick - s.get("swapped", -1000) >= 60:
                s["swapped"] = tick
                self.send(["+0 press y-button 4t"])
            return True
        if self.look_to((a[3][0], a[3][1], a[3][2] + 0.45), pos, fw, tick, 14.0) or 0 <= tick - s.get("struck7", -1000) < 30:
            return True
        s["struck7"], s["strikes"] = tick, s.get("strikes", 0) + 1
        self.log("t%d a blow with the blade (%d) at actor %d, %.1f away, its body and shield %s; the unit's shield %.2f" % (
            tick, s["strikes"], a[0], d, "%.2f" % a[5] if a[5] is not None else "-", (s.get("vit_now") or (0.0,) * 4)[3]))
        self.send(["+0 press right-trigger 6t"])
        return True

    def take_blade(self, seconds, tick, pos, fw):
        """To the nearest of the blades that lie on the top floor, and the action button held over it."""
        s = self.s
        gone = s.setdefault("blades_gone", {})
        there = [b for b in BLADES7 if not 0 <= tick - gone.get(b, -10000) < 1500] or list(BLADES7)
        b = s.get("blade7")
        if b not in there:
            b = s["blade7"] = min(there, key=lambda b: dxy(self.swung(b), pos))
            s.pop("web", None)
        if not self.walk_web("a blade", self.swung(b), 0.5, seconds, tick, pos, fw):
            return
        if 0 <= tick - s.get("grab7", -1000) < 60:
            return
        s["grabs"] = s.get("grabs", 0) + 1 if 0 <= tick - s.get("grab7", -1000) < 200 else 1
        s["grab7"] = tick
        self.log("t%d the action button over a blade at %s (%d)" % (tick, self.where(pos), s["grabs"]))
        self.send(["+0 stick left 0 0", "+0 press x-button 40t"])
        if s["grabs"] >= 4:
            gone[b], s["grabs"] = tick, 0

    def down7(self, seconds, tick, reads, pos, fw):
        """Back to the plate in the middle and down again by its control, which works once the lift hangs on the falling part (device
        393 at 1)."""
        s = self.s
        if pos[2] < 50.0:
            self.passed(seconds, tick, pos, "down from the top floor")
            return
        # (the plate waits where the floor round it hangs now)
        self.named(tick, reads, ALL7)
        if self.swung(pos, True)[2] < 91.5:                         # (on its way down)
            self.rest(fw, tick)
            return
        middle = (PLATE7[0], PLATE7[1], self.swung((*PLATE7[:2], 92.1))[2])
        if dxy(pos, middle) > 0.6 and not (dxy(pos, middle) < 1.2 and 0 <= tick - s.get("pressed7", -1000) < 240):
            self.walk_web("the plate", middle, 0.5, seconds, tick, pos, fw)
            return
        if self.look_to((CONTROL7[0], CONTROL7[1], pos[2] + CONTROL7[2] - PLATE7[2]), pos, fw, tick, 8.0):
            return
        if not 0 <= tick - s.get("pressed7", -1000) < 120:
            again = 0 <= tick - s.get("pressed7", -1000) < 240
            s["pressed7"] = tick
            self.log("t%d the lift down: the action button at its control%s, from %s; device 393 at %s" % (
                tick, ", a step nearer" if again else "", self.where(pos), s.get("dev", {}).get(393)))
            self.send((["+0 stick left 0 0.6", "+10t stick left 0 0"] if again else ["+0 stick left 0 0"]) + ["+2t press x-button 30t"])

    def back7(self, seconds, tick, pos, goal, fw):
        """The seventh level's waits after its core's lift has come down again: through the core to its north door; the drop
        down the shaft; the scene that puts the unit in a flying vehicle, and the one after the flight; and the last room until
        the level is over. True while one of them is the goal."""
        s, here, runs = self.s, self.frame(pos), self.s.get("threads") or {}
        since = tick - (s["passed"][-1][1] if s["passed"] else tick)
        if goal == "core8":
            # (script 278 waits for its group of five squads to fall, and nothing on the way does: the north door is open and
            # script 282, begun by volume 49 behind it, takes the group away)
            # (or beyond that door already: from the checkpoint the next script makes)
            if (dxy(pos, STAND8) <= 1.2 or 7.5 < pos[1] < 15.5 and abs(pos[0]) < 3.0) and abs(pos[2] - STAND8[2]) < 1.5:
                self.passed(seconds, tick, pos, "at the core's north door")
            else:
                if dxy(pos, STAND8) <= 1.2 and pos[2] > STAND8[2] + 1.5 and not 0 <= tick - s.get("above8", -10000) < 1200:
                    s["above8"] = tick
                    self.log("t%d a floor above the core's north door, at %s: down again by the ramp's side" % (tick, self.where(pos)))
                    self.reset_walk()
                self.stand_at(goal, (STAND8[0], STAND8[1], STAND8[2] - START6[2]), seconds, tick, pos, fw, 1.0, 1.5)
            return True
        if goal == "fall7":
            if here[2] + START6[2] < 17.0:
                self.passed(seconds, tick, pos, "down the shaft")
            elif dxy(pos, (0.1, 14.6)) > 0.5 and here[1] < 14.4:
                self.stand_at(goal, (0.1, 14.6, 25.0 - START6[2]), seconds, tick, pos, fw, 0.4)
            elif not 0 <= tick - (s.get("pending") or {}).get("t0", -1000) < 30:
                self.push(pos, fw, (0.1, 15.9, pos[2]), 24, tick, "drop", pace=0.5)
            return True
        if goal in ("scene7", "land7"):
            if goal == "land7" and since > 60 and not s.get("seat") and dxy(pos, (114.9, -8.7)) < 3.0:
                self.passed(seconds, tick, pos, "the scene after the flight is over")
            elif self.o["skip"] and since >= 60 and not 0 <= tick - s.get("skip7", -10000) < 150:
                s["skip7"] = tick
                self.send(["+0 press a-button 4t"])
            return True
        if goal == "boss7":
            # (nobody near for 300 ticks: its scenes, which the A button skips; the level's end is seen by the next one's volumes)
            if [a for a in s.get("actors") or () if self.enemy(a[2]) and math.dist(a[3], pos) <= 40.0] or not 0 <= tick - s.get("boss7", tick + 1):
                s["boss7"] = tick
            if tick - s["boss7"] >= 300 and self.o["skip"] and not 0 <= tick - s.get("skip7", -10000) < 150:
                s["skip7"] = tick
                self.send(["+0 press a-button 4t"])
            if (s.get("vit_now") or (0,) * 4)[3] < 0.95 or not self.hunt(seconds, tick, pos, fw, 40.0):
                self.forget_spent(tick)
                self.rest(fw, tick)
            return True
        return False

    def rooms7(self, seconds, tick, pos, goal, fw):
        """The seventh level's waits: in its first room until script 171, which opens the far door, has ended; on the lift until
        it is at the shaft's foot; in the hall below until script 208 runs; between the two doors
        after it; before the core until its two squads have fallen; and on its lift until that goes up. True while one of them is the goal."""
        # (a script not woken yet is among the threads too, with nothing to evaluate: a run took that for its running)
        s, here, runs = self.s, self.frame(pos), self.s.get("threads") or {}
        if goal == 4016 and runs.get(171) and not runs.get(168) and s["passed"]:
            self.log("t%d back to the first room: script 171 still runs" % tick)
            s["goal"] -= 1
            s["passed"].pop()
            self.reset_walk()
            goal = "hall7"
        if goal == "hall7":
            if 171 in runs:
                s["wait7"] = tick
            if 171 not in runs and 0 <= tick - s.get("wait7", tick + 1) < 3000 or runs.get(168) or (s.get("dev", {}).get(370) or 0.0) >= 0.5:
                self.passed(seconds, tick, pos, "script 171 has ended: the far door is free")
            elif (s.get("vit_now") or (0,) * 4)[3] < 0.95 or not self.hunt(seconds, tick, pos, fw, 16.0):
                self.forget_spent(tick)
                self.stand_at(goal, (WAIT7[0], WAIT7[1], WAIT7[2] - START6[2]), seconds, tick, pos, fw, 1.5)
            return True
        # (the hall's south door is free from the tick this was first seen; a set back, or a save gone on from, to before that
        # tick shuts it again: a run went on to the shut door)
        free = s.get("south7")
        free = free is not None and free is not True and tick >= free
        if not free and goal in ("yard7", 4022) and (
                runs.get(221) or runs.get(208) or (s.get("dev", {}).get(367) or 0.0) >= 0.3 or goal == 4022 and here[1] < 43.6):
            s["south7"], free = tick, True
        if goal == 4022 and not free and s["passed"]:
            self.log("t%d back to the hall's stand: its south door is not free yet" % tick)
            s["goal"] -= 1
            s["passed"].pop()
            self.reset_walk()
            goal = "yard7"
        if goal == "yard7":
            # (its waves come by themselves; at their end script 224 frees the south door, 367, and wakes 221; it waits then until
            # the unit is behind that door or the group has fallen, and wakes 208. A run, waiting for 208, fought on in the hall
            # for 5,600 ticks after the door was free)
            if free and (s.get("vit_now") or (0,) * 4)[3] >= 0.95:
                self.passed(seconds, tick, pos, "the hall's south door is free (script 221, device 367)")
            elif (s.get("vit_now") or (0,) * 4)[3] < 0.95 or not self.hunt(seconds, tick, pos, fw, 26.0):
                self.forget_spent(tick)
                self.stand_at(goal, (YARD7[0], YARD7[1], YARD7[2] - START6[2]), seconds, tick, pos, fw, 2.0)
            return True
        if goal == "door7":
            # (script 208 wakes 233 as it frees the door. The squads beyond, of two sides, fight one another and the unit's
            # friends meanwhile: it goes 300 ticks later, and with a full shield)
            if not (runs.get(233) or (s.get("dev", {}).get(356) or 0.0) >= 0.3 or 0 <= tick - s.get("free7", tick + 1) < 3000):
                s.pop("free7", None)
            elif not 0 <= tick - s.get("free7", tick + 1) < 3000:
                s["free7"] = tick
            if here[1] < 36.6 or "free7" in s and tick - s["free7"] >= 300 and (s.get("vit_now") or (0,) * 4)[3] >= 0.95:
                self.passed(seconds, tick, pos, "the south door is free (script 233, device 356)")
            else:
                self.stand_at(goal, (DOOR7[0], DOOR7[1], DOOR7[2] - START6[2]), seconds, tick, pos, fw, 0.6)
            return True
        if goal == "core7":
            # (script 252, the unit in volume 32: it places two squads in the core and waits for both to have fallen; then a
            # scene, which the A button skips, puts the unit inside, and script 236 is woken)
            near = [a for a in s.get("actors") or () if self.enemy(a[2]) and math.dist(a[3], pos) <= 26.0]
            if near or not 0 <= tick - s.get("core7", tick + 1):
                s["core7"] = tick
            # (an enemy inside is gone to from the stand before the door only: a run that saw one from the ramp's end pushed at the
            # wall beside the door)
            if dxy(pos, CORE7) < 1.3:
                s["stood7"] = tick
            if runs.get(236) or runs.get(250):
                self.passed(seconds, tick, pos, "the core's two squads have fallen and the scene is over (script 236)")
                # (the scene has moved the unit: what it walked before is no way back)
                for k in ("retreat", "hunted"):
                    s.pop(k, None)
                s["trail"], s["trail_full"] = [], []
                self.reset_walk()
            elif (s.get("vit_now") or (0,) * 4)[3] < 0.95 or not 0 <= tick - s.get("stood7", tick + 1) < 6000 or \
                    not self.hunt(seconds, tick, pos, fw, 26.0):
                self.forget_spent(tick)
                self.stand_at(goal, (CORE7[0], CORE7[1], CORE7[2] - START6[2]), seconds, tick, pos, fw, 1.0)
                if tick - s["core7"] >= 300 and self.o["skip"] and not 0 <= tick - s.get("skip7", -10000) < 150:
                    s["skip7"] = tick
                    self.send(["+0 press a-button 4t"])
            return True
        if goal == 4067 and here[2] + START6[2] < 28.8:
            # (squads 109 and 110 go up the ramp as the unit comes, at war with others above: units that went up among them were
            # dead within 250 ticks, try after try. So it stands behind the ramp's corner, where nothing hits it and the game makes
            # a checkpoint, until they are gone or have long stopped on the first landing)
            if not 0 <= tick - s.get("lee7", tick + 1) < 3000:
                s["lee7"] = tick
            there = [a for a in s.get("actors") or () if a[1] in RAMP_SQUADS7]
            if tick - s["lee7"] >= 1200 or tick - s["lee7"] >= 120 and not there and (s.get("vit_now") or (0,) * 4)[3] >= 0.95:
                return False
            self.stand_at("lee7", (LEE7[0], LEE7[1], LEE7[2] - START6[2]), seconds, tick, pos, fw, 0.6)
            return True
        if goal == "ride7" and here[2] + START6[2] < 28.0 and s["passed"]:
            self.log("t%d off the core's upper floor at %s: the way up to it again" % (tick, self.where(pos)))
            s["goal"] -= 1
            s["passed"].pop()
            self.reset_walk()
            return True
        if goal == "ride7":
            lift = s.get("dev", {}).get(372)
            if here[2] + START6[2] > 36.0:
                self.passed(seconds, tick, pos, "the core's lift goes up (device 372), through volume 46")
            elif lift is None or lift > 0.01 and dxy(pos, PLATE7) > 2.0:
                self.stand_at(goal, (SIDE7[0], SIDE7[1], SIDE7[2] - START6[2]), seconds, tick, pos, fw, 0.6)
            elif dxy(pos, PLATE7) > (1.0 if 0 <= tick - s.get("pressed7", -1000) < 240 else 0.4):
                self.stand_at(goal, (PLATE7[0], PLATE7[1], PLATE7[2] - START6[2]), seconds, tick, pos, fw, 0.4)
            elif lift > 0.01 or self.look_to(CONTROL7, pos, fw, tick, 8.0):
                pass
            elif not 0 <= tick - s.get("pressed7", -1000) < 120:
                # (its reach is short: a press from 0.95 off was taken twice, four from 1.26 off were not. So a step up to
                # it, which is ahead, before every press after the first)
                again = 0 <= tick - s.get("pressed7", -1000) < 240
                s["pressed7"] = tick
                s.pop("pending", None)
                self.log("t%d the core's lift: the action button at its control%s, from %s" % (
                    tick, ", a step nearer" if again else "", self.where(pos)))
                self.send((["+0 stick left 0 0.6", "+10t stick left 0 0"] if again else ["+0 stick left 0 0"]) + ["+2t press x-button 30t"])
            return True
        if goal == "mouth7":
            # (the lift starts once the unit has been on it: whoever stands there is fought from the passage's end first)
            near = [a for a in s.get("actors") or () if self.enemy(a[2]) and math.dist(a[3], pos) <= 13.0 and
                    abs(a[3][2] - pos[2]) <= 3.0]
            if near or dxy(pos, MOUTH7) > 1.2 or not 0 <= tick - s.get("mouth7", tick + 1):
                s["mouth7"] = tick
            if here[2] + START6[2] < 51.0 or here[1] < 86.0 or tick - s["mouth7"] >= 240 or tick - s["passed"][-1][1] > 3600:
                self.passed(seconds, tick, pos, "nobody left on the lift that is seen from the passage")
            else:
                self.stand_at(goal, (MOUTH7[0], MOUTH7[1], MOUTH7[2] - START6[2]), seconds, tick, pos, fw, 0.8)
            return True
        if goal == "lift7":
            height = here[2] + START6[2]
            if height < 23.0:
                self.passed(seconds, tick, pos, "the lift is at the shaft's foot")
            elif height > 51.0 and dxy(pos, LIFT7) > 2.0:
                self.stand_at(goal, (LIFT7[0], LIFT7[1], LIFT7[2] - START6[2]), seconds, tick, pos, fw, 1.0)
            elif dxy(pos, LIFT7) > 2.5 and tick >= s.get("back7", 0):
                s["back7"] = tick + 40          # (a fight's steps have taken it to the plate's side)
                self.push(pos, fw, tuple(self.unframe((LIFT7[0], LIFT7[1]))) + (pos[2],), 12, tick, "away")
            else:
                self.rest(fw, tick)
            return True
        return False

    def rooms6(self, seconds, tick, pos, goal, fw):
        """The sixth level's waits: at the lock's door until it opens, in the lock until the level has gone over to its
        structure 3 and the door beyond is open, before the lift until it has come up, and on it while it goes down. True
        while one of them is the goal."""
        if self.s.get("seventh"):
            return self.rooms7(seconds, tick, pos, goal, fw)
        s, ex = self.s, self.s.get("ex") or {}
        is_open = lambda n: (s.get("dev", {}).get(n) or 0.0) >= 0.9
        lift = s.get("dev", {}).get(222)                # (0 while it is up, 1 at its foot)
        if goal == "door6":
            if is_open(228) or s.get("vit_now") and self.frame(pos)[0] > 98.4:
                self.passed(seconds, tick, pos, "the lock's door is open (device 228)")
            else:
                self.stand_at(goal, (DOOR6[0], DOOR6[1], DOOR6[2] - START6[2]), seconds, tick, pos, fw)
        elif goal == "lock6":
            if ex.get("structure") == 3 and (is_open(229) or self.frame(pos)[0] > 103.6):
                self.passed(seconds, tick, pos, "the door beyond the lock is open (device 229), structure 3")
            else:
                self.stand_at(goal, (LOCK6[0], LOCK6[1], LOCK6[2] - START6[2]), seconds, tick, pos, fw)
        elif goal == "lift6":
            if lift is None or lift > 0.02 or (s.get("lift_low") or tick + 1) > tick:
                s["lift_low"] = tick
            if tick - s["lift_low"] >= 60 and tick - s["passed"][-1][1] >= 200:
                self.passed(seconds, tick, pos, "the lift is up (device 222)")
            else:
                self.stand_at(goal, (WAIT6[0], WAIT6[1], WAIT6[2] - START6[2]), seconds, tick, pos, fw)
        elif goal == "west6":
            # (a goal of its own: a rail and a gap are round the plate's other sides, and from them its middle is the nearest place)
            if dxy(pos, WEST6) <= 0.7:
                self.passed(seconds, tick, pos, "west of the lift")
            else:
                self.stand_at(goal, (WEST6[0], WEST6[1], WEST6[2] - START6[2]), seconds, tick, pos, fw, 0.7)
        elif goal == "ride6":
            if self.frame(pos)[2] + START6[2] < 44.0:
                self.passed(seconds, tick, pos, "the lift is down")
            elif dxy(pos, LIFT6) > 0.45:
                self.stand_at(goal, (LIFT6[0], LIFT6[1], LIFT6[2] - START6[2]), seconds, tick, pos, fw, 0.4)
            elif self.look_to(LIFT_CONTROL6, pos, fw, tick, 15.0):
                pass                    # (a fight on the lift had turned a unit away: 230 presses beside the control did nothing)
            elif (lift or 0.0) <= 0.02 and tick - s.get("pressed6", -1000) >= 90 or s.get("pressed6", 0) > tick:
                # (it goes down by the control at its east edge)
                s["pressed6"] = tick
                s.pop("pending", None)
                self.log("t%d the lift's control: the action button, from %s" % (tick, self.where(pos)))
                self.send(["+0 stick left 0 0", "+0 press x-button 30t"])
        elif goal == "panel6" or goal == "arena6" and not is_open(238) and s.get("dev", {}).get(242, 1.0) <= 0.02:
            if (s.get("dev", {}).get(242) or 0.0) > 0.02:
                self.passed(seconds, tick, pos, "the great machine has left its place (device 242)")
            elif dxy(pos, PANEL6) > 0.4:
                self.stand_at("panel6", (PANEL6[0], PANEL6[1], PANEL6[2] - START6[2]), seconds, tick, pos, fw, 0.4)
            elif self.look_to(CONTROL6, pos, fw, tick, 8.0):
                pass                    # (a control is used only by a unit that looks at it: a run pressed eight times beside it)
            elif tick - s.get("pressed6", -1000) >= 120 or s.get("pressed6", 0) > tick:
                s["pressed6"] = tick
                s.pop("pending", None)
                self.log("t%d the great machine's control: the action button, from %s" % (tick, self.where(pos)))
                self.send(["+0 stick left 0 0", "+0 press x-button 30t"])
        elif goal == "arena6":
            # (its waves come by themselves, some only after minutes, until script 313 opens the door at the room's west end)
            if is_open(238):
                self.passed(seconds, tick, pos, "the door under the lift is open (device 238): the room is won")
            elif (s.get("vit_now") or (0,) * 4)[3] < 0.95 or not self.hunt(seconds, tick, pos, fw, 30.0):
                self.forget_spent(tick)
                self.rest(fw, tick)
        elif goal == "halls6":
            # (the last room's two doors up on its gallery, 221 on the north side and 215 on the south: script 345 opens one, at
            # random, and nothing that is read says which. Each is stood before for 500 ticks in its turn)
            side = s.get("hall6") or (1 if (tick - s["passed"][-1][1]) // 1200 % 2 == 0 else -1)
            here = self.frame(pos)
            if abs(here[1]) > 7.8 and here[2] + START6[2] > 27.0:
                self.passed(seconds, tick, pos, "through the %s door of the gallery" % ("north" if here[1] > 0 else "south"))
            else:
                if s.get("hall6") is None and is_open(221 if side > 0 else 215):
                    s["hall6"] = side
                way = [(x, y * side, z) for x, y, z in HINTS["halls6"]]
                x, y, z = way[-1] if s.get("hall6") else way[-2]
                if dxy(pos, (x, y)) <= 0.5:
                    self.rest(fw, tick)
                elif self.approach("halls6", ((1.0, 0.0, 0.0), (0.0, 1.0, 0.0), (0.0, 0.0, 1.0), (x - 0.4, y - 0.4, z + START6[2] - 1.0),
                                              (0.8, 0.8, 2.0)), pos, fw, tick, seconds, {"halls6": way}):
                    self.reset_walk()
        elif goal == "board6":
            self.stand_at(goal, (HALL6[0], HALL6[1], HALL6[2] - START6[2]), seconds, tick, pos, fw)
        elif goal == "fly6":
            here = self.frame(pos)
            if abs(here[0]) <= 15.0 and 129.0 <= here[1] <= 143.0:
                self.passed(seconds, tick, pos, "on the landing")
            elif here[0] > 110.0:
                self.log("t%d on foot in the last room again: to a vehicle" % tick)
                s["goal"] = self.goals.index("board6")
                self.reset_walk()
        elif goal == "siege6":
            if s["globals"].get(27):
                self.passed(seconds, tick, pos, "global 27: the landing is won")
            else:                       # (nobody is gone to: they are eight, and the waits end without)
                self.stand_at(goal, (HIDE6[0], HIDE6[1], HIDE6[2] - START6[2]), seconds, tick, pos, fw, 0.8)
        else:
            return False
        return True

    def peeked(self):
        """Whether the unit has been in volume 80 since the save it goes on from, which begins the waits before global 27."""
        return 0 <= (self.s.get("prev_tick") or 0) - self.s.get("peek6", 1 << 30)

    def fly(self, seconds, tick, pos):
        """In the sixth level's flying vehicle: along FLY6 with the move stick ahead and the view on the next place, the way it
        flies, and out of it over the landing. True while the unit sits in one."""
        s, seat = self.s, self.s.get("seat")
        r, goal = s.get("fly"), self.goals[s["goal"]]
        seventh = goal in ("scene7", "fly7")
        if not seat or seat["seat"] != 0 or goal not in ("board6", "fly6") and not seventh:
            if r:
                s.pop("fly")
                self.send(["+0 drop", "+0 stick left 0 0", "+0 stick right 0 0"])
                self.reset_walk()
                for k in ("trail", "trail_full", "retreat", "restored", "return", "take"):
                    s.pop(k, None)              # (what it walked before is no way back: a run, on the landing, was sent 174 off)
                self.log("%.1f s t%d: out of the vehicle at %s after %d ticks in the air" % (
                    seconds, tick, self.where(pos), tick - r["t0"]))
            return False
        if not seventh and abs(pos[0]) < 47.0 and pos[1] > 100.5 and not self.peeked():
            s["peek6"] = tick
            self.log("%.1f s t%d: in volume 80 at %s: its waits are on, and back" % (seconds, tick, self.where(pos)))
        way = FLY7 if seventh else FLY6 if s["globals"].get(27) else PEEK6
        if r and r.get("way") != way:
            r = None
        first = len(FLY6) - 2 if way is PEEK6 and self.peeked() else 0
        dist = lambda k: math.dist(pos, way[k])
        if r is None or r["tick"] > tick or r["handle"] != seat["handle"]:
            for k in ("board", "pending", "retreat", "take", "rush", "return", "hunted"):
                s.pop(k, None)
            self.fight_end(tick, "in a vehicle")
            self.reset_walk()
            r = s["fly"] = {"t0": tick, "tick": tick, "handle": seat["handle"], "i": min(range(first, len(way) if first or way is not PEEK6 else 5), key=dist),
                            "last": pos, "way": way,
                            "slow": 0, "back": -1, "out": -1000, "said": -1000}
            self.log("%.1f s t%d: in the flying vehicle at %s" % (seconds, tick, self.where(pos)))
            if goal in ("board6", "scene7"):
                self.passed(seconds, tick, pos, "in the vehicle's seat")
        ticks, moved = tick - r["tick"], math.dist(pos, r["last"])
        if not ticks:
            return True
        r["tick"], r["last"] = tick, pos
        last = len(way) - 1
        if way is FLY7 and pos[0] > 104.5 and abs(pos[1]) < 10.0 and 23.2 < pos[2] < 36.0:
            self.passed(seconds, tick, pos, "in volume 54, the hall: a scene takes the unit out of the vehicle")
            return True
        while r["i"] < last and dist(r["i"]) < (6.0 if r["i"] < last - 1 else 4.0):
            r["i"] += 1
        while way is FLY7 and 0 < r["i"] < last and sum((p - q) * (e - q) for p, q, e in zip(pos, way[r["i"] - 1], way[r["i"]])) >= \
                math.dist(way[r["i"] - 1], way[r["i"]]) ** 2:
            r["i"] += 1                                         # (past it, if not near it)
        to, far = way[r["i"]], dist(r["i"])
        if way is FLY7:
            # (the line itself is followed, 9 ahead of the unit, not only its places: a height once lost comes back on the way)
            # (and lower or higher by what it has been off for a while: a run flew 5 over it for 40 with the view on it all the time)
            to = self.along(way, r["i"], pos, 9.0)
            r["sag"] = max(-6.0, min(14.0, r.get("sag", 0.0) + 0.012 * ticks * (pos[2] - self.along(way, r["i"], pos, 0.0)[2])))
            to = (to[0], to[1], to[2] - r["sag"])
            if r.get("away", -1) > tick:                    # (it stood twice: to a place before, and in again)
                to = way[max(0, r["i"] - 2)]
        if r["i"] == last and (far < 2.0 or dxy(pos, to) < 3.0 and pos[2] < to[2] + 1.1):
            if tick - r["out"] >= 60:
                r["out"] = tick
                self.log("t%d at the way's end at %s: out of the vehicle" % (tick, self.where(pos)))
                self.send(["+0 drop", "+0 stick left 0 0", "+0 stick right 0 0", "+0 press x-button 35t"])
            return True
        yaw, pitch = s.get("view") or self.view(s["fw_seen"])
        err = (math.degrees(math.atan2(to[1] - pos[1], to[0] - pos[0])) - yaw + 180.0) % 360.0 - 180.0
        up = math.degrees(math.atan2(to[2] - pos[2], max(dxy(to, pos), 0.5))) - pitch
        # (into the hall at full speed: flown slowly it climbs, whatever its nose points at, and ended up under the roof there)
        ahead = 0.0 if abs(err) > 70.0 else 1.0 if far > 20.0 or r["i"] < last - 1 or way is FLY7 else 0.6 if far > 8.0 else 0.35
        r["slow"] = r["slow"] + ticks if moved < 0.02 * ticks and ahead else 0
        if r["slow"] >= 60:
            r["slow"], r["back"] = 0, tick + 45
            self.log("t%d it stands at %s, %+.0f and %+.0f degrees to turn: back" % (tick, self.where(pos), err, up))
            if way is FLY7 and 0 <= tick - r.get("stood", -1000) < 400:
                r["away"], r["i"] = tick + 300, max(1, r["i"] - 1)
            r["stood"] = tick
        pace = self.running_pace()
        lines = [(0, "stick left 0 %.2f" % (-1.0 if r["back"] > tick else ahead)), (50, "stick left 0 0")]
        ex, ey = (max(-60.0, min(60.0, e)) for e in (err, up))
        if self.look is not None and max(abs(ex), abs(ey)) >= 1.5:
            v, long = self.look.push(ex if abs(ex) >= 1.0 else 0.0, ey if abs(ey) >= 2.0 else 0.0, max(4, ticks) / pace, self.look_held)
            x, y = self.look.stick(-v[0], v[1])
            lines += [(0, "stick right %.3f %.3f" % (x, y)), (long * pace, "stick right 0 0")]
        else:
            lines.append((0, "stick right 0 0"))
        self.send_timed(lines, pace, {})
        if tick - r["said"] >= 60:
            r["said"] = tick
            self.log("t%d flying at %s: %.2f a tick, to place %d of %d, %.1f off, the view %+.0f and %+.0f degrees off" % (
                tick, self.where(pos), moved / ticks, r["i"] + 1, len(way), far, err, up))
        return True

    @staticmethod
    def along(way, i, pos, ahead):
        """The place on a flight's line that lies ahead of the one nearest pos, on the stretch that ends at place i or after it."""
        a, b = way[max(0, i - 1)], way[i]
        long = math.dist(a, b) or 1.0
        at = max(0.0, min(long, sum((p - q) * (e - q) for p, q, e in zip(pos, a, b)) / long)) + ahead
        while at > long and i < len(way) - 1:
            at, i = at - long, i + 1
            a, b = way[i - 1], way[i]
            long = math.dist(a, b) or 1.0
        at = min(at, long) / long
        return tuple(q + at * (e - q) for q, e in zip(a, b))

    def waves4(self, seconds, tick, pos, fw):
        """The fourth level's first waves: in its yard, between fights at one place; an enemy read within 40
        that has not come for 400 ticks is gone to. The scripts count its dead, and its first ones stand off."""
        s = self.s
        quiet = tick - max(s.get("hit_at", 0), (s.get("fight") or {}).get("ended", 0), s["passed"][-1][1])
        # (from the start's own floor down into the yard first, unless the enemy is up there too: a run had come
        # up there again and pushed at its wall for 7,900 ticks, toward eight enemies in the yard below, one after the other)
        up = not s.get("hunted") and self.frame(pos)[1] < 8.0 and not any(
            self.enemy(a[2]) and math.dist(a[3], pos) <= 40.0 and self.frame(a[3])[1] < 8.0 for a in s.get("actors") or ())
        if (s.get("hunted") or quiet >= 400 and not up) and (s.get("vit_now") or (0, 0, 0, 0))[3] >= 0.95 and \
                self.hunt(seconds, tick, pos, fw, 40.0):
            return
        yard = self.unframe(YARD4)
        z = START4[2] + YARD4[2]
        if dxy(pos, yard) > 1.0 and s.get("yards", 0) < 60:
            if self.approach("yard", ((1.0, 0.0, 0.0), (0.0, 1.0, 0.0), (0.0, 0.0, 1.0),
                                      (yard[0] - 0.8, yard[1] - 0.8, z - 1.0), (1.6, 1.6, 2.0)), pos, fw, tick, seconds):
                self.reset_walk()
            return
        self.rest(fw, tick)

    def stand_at(self, goal, place, seconds, tick, pos, fw, near=1.0, floor=None):
        """The walk to a place of the start's frame by the known way of that name, and the stand there, this near; with floor
        given, not where the unit is farther than that above or below it."""
        s = self.s
        x, y = self.unframe(place)
        z = START4[2] + place[2]
        here, pend = self.frame(pos), s.get("pending") or {}
        if goal == "aboard5" and here[0] > 1077.5 and here[1] < 641.6 and s.get("on_deck") is None:
            # (off the ledge's east curb first, no floor behind it: a run, one of six left on board, slid along a
            # friend from there and fell)
            if pend.get("why") != "curb" or tick >= pend["t0"] + pend["n"] + 2:
                self.push(pos, fw, tuple(self.unframe((1077.0, max(here[1], 637.6)))) + (pos[2],), 8, tick, "curb", pace=0.5)
            return
        if pend.get("why") == "curb":
            s.pop("pending")
        if dxy(pos, (x, y)) <= near and (floor is None or abs(pos[2] - z) <= floor):
            self.rest(fw, tick)
        elif self.approach(goal, ((1.0, 0.0, 0.0), (0.0, 1.0, 0.0), (0.0, 0.0, 1.0), (x - 0.8 * near, y - 0.8 * near, z - 1.0),
                                  (1.6 * near, 1.6 * near, 2.0)),
                           pos, fw, tick, seconds):
            self.reset_walk()

    def body_frame(self, pos):
        """A place of the world in the platform's body's own frame, or None while the body is not read."""
        body = (self.s.get("platform") or {}).get("body")
        if not body:
            return None
        d = [pos[k] - body[3][k] for k in range(3)]
        return tuple(sum(d[k] * body[i][k] for k in range(3)) for i in range(3))

    def deck(self, seconds, tick, pos):
        """Whether the unit is on the fifth level's platform, kept in s["on_deck"] (the tick it came there), and to the log
        as it changes. What it walked before is no way back from there."""
        s, at = self.s, self.body_frame(pos)
        on = at is not None and "goal" in s and self.goals[s["goal"]] == "aboard5" and \
            -6.0 <= at[0] <= 7.0 and abs(at[1]) <= 2.9 and 0.6 <= at[2] <= (3.9 if s.get("on_deck") is None else 5.3)
        # (the roof over its slope, 4.3 up, is a part of it once the unit has come down on it: a run stood on that)
        if on == (s.get("on_deck") is not None):
            return
        if on:
            s["on_deck"], s["in85"], s["fronts"], s["due"], s["lured"] = tick, None, 0, 1, None
            s["calls"], s["called"], s["roof5"] = 0, None, None
            self.log("%.1f s t%d: on the platform, at (%.2f, %.2f, %.2f) of its body's frame" % ((seconds, tick) + at))
        else:
            s["on_deck"] = s["in85"] = None
            self.log("%.1f s t%d: off the platform again at %s" % (seconds, tick, self.where(pos)))
        for k in ("retreat", "hunted"):
            s.pop(k, None)
        s["trail"], s["trail_full"] = [], []
        self.reset_walk()

    def aboard(self, seconds, tick, pos, fw):
        """The fifth level's platform at its last place: from the ledge's rim onto its upper floor, once it has stood still
        for 120 ticks and nobody was up there for a while; to that floor's front, and from there, QUIET5 ticks after the
        last fight, down to volume 85 inside it, back up to the front, and after as long a time again to those who are
        left. False while the walk to the ledge goes on."""
        s = self.s
        p, at = s.get("platform") or {}, self.body_frame(pos)
        if at is None:
            return False
        x, y, z = at
        body, fought = p["body"], max((s.get("fight") or {}).get("ended", 0), s.get("hit_at", 0))
        if s.get("on_deck") is not None:
            if self.burster(tick):
                self.send(["+0 press y-button 4t"])
            quiet = tick - max(s["on_deck"], s.get("front_at") or 0, fought if fought <= tick else 0)
            box = lambda q, r: tuple(body[:3]) + (self.on_platform([v - 0.5 * r for v in q]), (r, r, 1.2))
            walk = lambda name, q, way, r=1.0: self.approach(name, box(q, r), pos, fw, tick, seconds,
                                                             {name: [self.frame(self.on_platform(w)) for w in way]})
            roof = s.get("roof5")
            if roof and not roof.get("there"):
                if walk("roof5", ROOF5[-1], [(a, b * roof["side"], c) for a, b, c in ROOF5]):
                    roof["there"] = tick
                    self.reset_walk()
                    self.log("%.1f s t%d: on the platform's roof, at %s, shield %.2f, after %d ticks" % (
                        seconds, tick, self.where(pos), (s.get("vit_now") or (0,) * 4)[3], tick - roof["tick"]))
                return True
            if roof:
                if (s.get("vit_now") or (0,) * 4)[3] < 0.95 or tick - max(roof["there"], fought if fought <= tick else 0) < 150:
                    s.pop("pending", None)
                    if not self.look_at(self.on_platform((-4.4, 0.0, 3.6)), pos, fw, tick):
                        self.send(["+0 stick left 0 0"])
                    return True
                s["roof5"], s["due"] = None, s.get("fronts", 0) + 1
                self.reset_walk()
                self.log("%.1f s t%d: off the roof again to the front" % (seconds, tick))
            below = self.aboard_below(pos)
            if s.get("called") and s["called"]["tick"] < fought <= tick:
                s["called"], s["call_at"], s["due"] = None, s["called"]["tick"], s.get("fronts", 0) + 1     # (met on the way)
            if s.get("fronts", 0) < s.get("due", 1):
                front = self.frame(self.on_platform(FRONT5[-1]))
                if dxy(self.frame(pos), front) > 0.6 or abs(z - FRONT5[-1][2]) > 0.8:
                    way = OFF5 if z >= 3.8 else [(a, math.copysign(b, y), c) for a, b, c in ROOF5[2::-1]] + FRONT5[-1:] \
                        if x < 0.5 and abs(y) > 1.1 and z >= 2.6 else DOWN5[::-1] if x < 0.5 else FRONT5
                    box = tuple(body[:3]) + (self.on_platform([v - 0.5 for v in FRONT5[-1]]), (1.0, 1.0, 1.2))
                    self.approach("front5", box, pos, fw, tick, seconds, {"front5": [self.frame(self.on_platform(q)) for q in way]})
                    return True
                s["fronts"], s["front_at"], s["lured"] = s.get("due", 1), tick, None
                self.reset_walk()
                self.log("%.1f s t%d: at the platform's front, at %s" % (seconds, tick, self.where(pos)))
            elif s.get("called") or below and s.get("calls", 0) < CALLS5 and quiet >= CALL_QUIET5 and z > 2.2:
                self.call_up(seconds, tick, pos, fw, walk)
            elif quiet < QUIET5 and z > 2.2:
                s.pop("pending", None)
                if not self.look_at(self.on_platform((-1.2, 0.0, 3.2)), pos, fw, tick):
                    self.send(["+0 stick left 0 0"])
            elif not s.get("in85"):
                box85 = tuple(body[:3]) + (self.on_platform(BOX85[0]), BOX85[1])
                if self.approach("deck5", box85, pos, fw, tick, seconds, {"deck5": [self.frame(self.on_platform(q)) for q in DOWN5]}):
                    s["in85"], s["due"], s["calls"], s["call_at"] = tick, s.get("due", 1) + 1, 0, None
                    self.reset_walk()
            elif not self.hunt(seconds, tick, pos, fw, 14.0):
                self.forget_spent(tick)
                self.rest(fw, tick)
            return True
        if tick - s.get("crew_said", -10 ** 6) >= 150 or tick < s.get("crew_said", 0):
            s["crew_said"] = tick
            self.log("t%d the platform's crew: %s" % (tick, "; ".join("%d of squad %s %s at (%.1f %.1f %.1f)" % (
                (n, squad, "-" if left is None else "%.2f" % left) + tuple(q)) for n, squad, left, q in self.crew()) or "nobody"))
        to = self.on_platform([min(max(v, lo + 0.6), hi - 0.6) if k < 2 else 3.2
                               for k, (v, lo, hi) in enumerate(zip((x, y, z), *DECK5))])
        far, here = dxy(to, pos), self.frame(pos)
        back = dxy(here, LEDGE5)
        if tick - p["still"] < 120 or not -0.8 <= pos[2] - to[2] <= 5.0 or far > ACROSS5 and back > 1.6:
            return False
        pend = s.get("pending")
        if pend and tick < pend["t0"] + pend["n"] + 40:
            return True
        s.pop("pending", None)
        if back > 0.35 and abs(here[2] - LEDGE5[2]) <= 0.5:     # (a jump from farther back falls short)
            lane = LEDGE5 if abs(here[0] - LEDGE5[0]) <= 0.15 or here[1] < 638.0 else (LEDGE5[0], 638.5)
            self.push(pos, fw, tuple(self.unframe(lane)) + (pos[2],), max(4, int(dxy(here, lane) / (0.5 * SPEED))), tick, "rim", pace=0.5)
            return True
        up = [a for a in s.get("actors") or () if self.enemy(a[2]) and
              (lambda q: abs(q[0]) <= 6.5 and abs(q[1]) <= 3.0 and 2.3 <= q[2] <= 4.6)(self.body_frame(a[3]))]
        rim = s.get("rim5")
        if not rim or not 0 <= tick - rim[1] <= 300:
            rim = s["rim5"] = [tick, tick, None]
        rim[1] = tick
        if up:
            rim[2] = tick
        # (somebody is up there: from the rim, 4 to 7 off, the fight has them before the unit is among them)
        alone = len(up) == 1 and tick - rim[0] >= 200 and (s.get("vit_now") or (0,) * 4)[3] >= 0.95       # (one is met up there)
        if up and not alone and tick - rim[0] < 4 * QUIET5 or not up and rim[2] is not None and tick - max(rim[2], fought if fought <= tick else 0) < 150:
            if rim[2] == tick and not s.get("rim_said") == rim[0]:
                s["rim_said"] = rim[0]
                self.log("%.1f s t%d: %d on the platform's upper floor: the stand at the rim, %s" % (
                    seconds, tick, len(up), self.where(pos)))
            place = min(up, key=lambda a: math.dist(a[3], pos))[3] if up else to
            if not self.look_at(place, pos, fw, tick):
                self.send(["+0 stick left 0 0"])
            return True
        s["crossings"] = s.get("crossings", 0) + 1
        self.log("%.1f s t%d: across to the platform, %.1f away and %.1f below, from %s (%d)" % (
            seconds, tick, far, pos[2] - to[2], self.where(pos), s["crossings"]))
        self.push(pos, fw, to, int(far / SPEED) + 6, tick, "across", jump=far > 1.5)
        # (let end before a fight, as every jump that has begun: a run had one begin 13 ticks into it, came down
        # on the deck's outer rim and slid off)
        s["pending"]["jump"] = far > 1.5
        return True

    def crew(self, low=0.4, high=5.6):
        """Those on the platform between two heights of its body's frame, as (record, squad, body and shield, place there)."""
        got = []
        for a in self.s.get("actors") or ():
            q = self.body_frame(a[3]) if self.enemy(a[2]) and (len(a) < 6 or a[5] is None or a[5] > 0.0) else None
            if q and -6.5 <= q[0] <= 7.0 and abs(q[1]) <= 3.0 and low <= q[2] < high:
                got.append((a[0], a[1], a[5] if len(a) > 5 else None, q))
        return got

    def aboard_below(self, pos):
        """Those on the platform's lower floor: the actors that are alive there, as actors() has them."""
        got = []
        for a in self.s.get("actors") or ():
            q = self.body_frame(a[3]) if self.enemy(a[2]) and (len(a) < 6 or a[5] is None or a[5] > 0.0) else None
            if q and -6.0 <= q[0] <= 7.0 and abs(q[1]) <= 3.0 and 0.4 <= q[2] < 2.5:
                got.append(a)
        return got

    def call_up(self, seconds, tick, pos, fw, walk):
        """Those on the platform's lower floor called up to the stand at the front: from the slope's head a grenade down to its
        foot, two the first time, or a shot with none held; then back to the front (due). A call that brought nobody up in
        CALL_QUIET5 ticks counts (calls), one that did does not."""
        s = self.s
        c = s.get("called")
        if c is None:
            if s.get("call_at") is not None and max((s.get("fight") or {}).get("ended", 0), s.get("hit_at", 0)) > s["call_at"]:
                s["calls"] = 0
            if not walk("call5", CALL5[-1], CALL5, 0.7):
                return
            c = s["called"] = {"tick": tick, "throws": 0, "at": -1000}
            self.reset_walk()
            self.log("%.1f s t%d: at the slope's head, %s: %d on the lower floor, grenades %s" % (
                seconds, tick, self.where(pos), len(self.aboard_below(pos)), s.get("grenades")))
        most, held = 1 if s.get("call_at") else 2, sum(s.get("grenades") or (0, 0))
        if tick - c["at"] >= 75 and c["throws"] < (most if held else min(c["throws"] + 1, 1)) and tick - c["tick"] < 400:
            if self.look_to(self.on_platform(FOOT5), pos, fw, tick):
                return
            c["throws"], c["at"] = c["throws"] + 1, tick
            self.send(["+0 stick left 0 0", "+0 press %s 4t" % ("left-trigger" if held else "right-trigger")])
            self.log("t%d %s down the slope from %s" % (tick, "a grenade" if held else "a shot", self.where(pos)))
        elif tick - c["at"] >= 45:
            s["called"], s["call_at"], s["calls"], s["due"] = None, tick, s.get("calls", 0) + 1, s.get("fronts", 0) + 1
            self.reset_walk()

    def look_to(self, place, pos, fw, tick, most=5.0):
        """One look push toward place on both axes, from the eye's height (0.62 over the unit's foot) to the place itself,
        where the view is most degrees or more off it: True while it turns."""
        self.look_state()
        self.s["aligning"] = tick
        yaw, pitch = self.s.get("view") or self.view(fw)
        if self.look_judge(tick, yaw, pitch):
            return True
        ex = (math.degrees(math.atan2(place[1] - pos[1], place[0] - pos[0])) - yaw + 180.0) % 360.0 - 180.0
        ey = math.degrees(math.atan2(place[2] - pos[2] - 0.62, max(dxy(place, pos), 0.1))) - pitch
        if max(abs(ex), abs(ey)) < most:
            return False
        line, ticks = self.look_both(ex, ey, tick, yaw, pitch) if self.look is not None else \
            self.look_push(*(("x", ex) if abs(ex) >= abs(ey) else ("y", ey)), tick, yaw, pitch)
        self.send([line, "+%dt stick right 0 0" % ticks])
        return True

    def refuge(self, seconds, tick, pos):
        """On the platform's upper floor with the shield under 0.45 and just hit: to its roof with no fight, for 500 ticks at
        most, by the side with the fewer enemies. True while the unit is on its way there."""
        s, at = self.s, self.body_frame(pos)
        if s.get("on_deck") is None or at is None:
            s["roof5"] = None
            return False
        r = s.get("roof5")
        if r is None:
            if (s.get("vit_now") or (1.0,) * 4)[3] >= 0.45 or not 2.4 <= at[2] < 3.8 or tick - s.get("hit_at", -10000) > 60 or \
                    tick - (s.get("roofed") or -10000) < 600:
                return False
            near = [self.body_frame(a[3]) for a in s.get("actors") or () if self.enemy(a[2])]
            near = [q for q in near if abs(q[0]) <= 7.0 and 0.8 <= abs(q[1]) <= 3.0 and q[2] >= 2.4]
            west = sum(1 for q in near if q[1] > 0)
            r = s["roof5"] = {"tick": tick, "side": 1 if west < len(near) - west or 2 * west == len(near) and at[1] >= 0 else -1}
            s["called"], s["lured"], s["roofed"] = None, None, tick
            self.fight_end(tick, "to the roof")
            s.pop("pending", None)
            self.reset_walk()
            self.log("%.1f s t%d: shield %.2f at %s: to the platform's roof by its %s side" % (
                seconds, tick, s["vit_now"][3], self.where(pos), "left" if r["side"] > 0 else "right"))
        if r.get("there"):
            return False
        if tick - r["tick"] > 500:
            s["roof5"] = None
            return False
        return True

    def lure(self, tick, pos):
        """On board of the platform, once one of those on its lower floor sees the unit on its way down: back up to the front
        with no fight, for 360 ticks at most, so that they follow it there one at a time. (A run stood its 900
        ticks, went down, and fought eight or nine in there for 1,600 ticks to its end.) True while it goes."""
        s, at = self.s, self.body_frame(pos)
        if s.get("on_deck") is None or at is None:
            return False
        since = s.get("lured")
        if since is not None:
            return 0 <= tick - since <= 360
        called = (s.get("called") or {}).get("throws", 0) > 0            # (at the slope's head, a grenade or a shot made)
        if s.get("roof5") or at[2] >= 2.7 and not called or s.get("due", 1) > 40 or not any(
                self.enemy(a[2]) and self.sees(a) and math.dist(a[3], pos) <= 9.0 for a in s.get("actors") or ()):
            return False
        self.fight_end(tick, "back up to the front")
        s["lured"], s["due"] = tick, s.get("due", 1) + 1
        if called:
            s["called"], s["call_at"], s["due"] = None, tick, s.get("fronts", 0) + 1
        s.pop("hunted", None)
        self.reset_walk()
        self.log("t%d seen on the way down, at %s: back up to the platform's front" % (tick, self.where(pos)))
        return True

    def forget_spent(self, tick):
        """At a stand where a script waits for a group to fall and hunt finds nobody: after 300 ticks of it those left alone
        (their places kept in s["spent"]) are enemies again. (A run stood 3.2 from the third level's last enemy,
        both weapons empty, for as long as it was watched: that one did not move, so it stayed left alone.)"""
        s = self.s
        idle = s.get("idle5")
        if not idle or not 0 <= tick - idle[1] <= 60:
            idle = s["idle5"] = [tick, tick]
        idle[1] = tick
        if tick - idle[0] >= 300 and not 0 <= tick - s.get("far_at", tick - 900) < 900:
            s["far_at"] = tick
            self.log("t%d nobody to go to for %d ticks; the enemies read: %s" % (tick, tick - idle[0], "; ".join(
                "squad %d at %s" % (a[1], self.where(a[3])) for a in s.get("actors") or () if self.enemy(a[2])) or "none"))
        if tick - idle[0] >= 300 and s.get("spent"):
            self.log("t%d nobody to go to for %d ticks: the %d left alone are enemies again" % (
                tick, tick - idle[0], len(s["spent"])))
            s.pop("idle5")
            s.pop("spent")

    def ambush(self, pos):
        """Whether the unit is where it fires at enemies that do not see it too, as far as AMBUSH_REACH: at the doorway of
        volume 17's floor, before 41. (Eleven or twelve stand in that room, most of them with their backs to it; a run
        walked by three of them into its middle and was fired at from both sides. The corner beside the
        doorway is its cover. One behind a wall is left alone after so many bursts that take nothing.)"""
        s = self.s
        if "goal" not in s or "origin" not in s or self.goals[s["goal"]] not in AMBUSH:
            return False
        x0, x1, y0, y1, z0, z1 = AMBUSH[self.goals[s["goal"]]]
        at = self.frame(pos)
        return x0 <= at[0] <= x1 and y0 <= at[1] <= y1 and z0 <= at[2] <= z1

    def head_of_stair(self, tick, pos, fw):
        """Before volume 17, at the head of the stair: no farther while one of script 346's two is by the doorway, its
        view there; until 300 ticks without a fight are over, or 2,500 in all. (They can die once the doors open. A run
        went by them, past the volume's trigger, which places twelve more before it, and had both sides'
        fire.)"""
        s, at = self.s, self.frame(pos)
        foes = [a for a in s.get("actors") or () if self.enemy(a[2]) and a[1] in UNDYING_SQUADS and
                math.dist(a[3], pos) <= 9.0 and abs(a[3][2] - pos[2]) <= 1.0]
        if not foes or not (15.0 <= at[0] <= 17.0 and -48.4 <= at[1] <= -46.4 and at[2] >= -4.4):
            return False
        h = s.get("head17")
        if not h or not 0 <= tick - h[0] <= 4000:
            h = s["head17"] = (tick, tick)
            self.log("t%d %d of script 346's by the doorway: the stand at the stair's head from %s" % (
                tick, len(foes), self.where(pos)))
        ended = (s.get("fight") or {}).get("ended", 0)
        since = max(h[1], ended if ended <= tick else 0)
        if tick - h[0] > 2500 or tick - since > 300:
            return False
        s.pop("pending", None)
        if not self.look_at(min(foes, key=lambda a: math.dist(a[3], pos))[3], pos, fw, tick):
            self.send(["+0 stick left 0 0"])
        return True

    def look_at(self, place, pos, fw, tick, most=12.0):
        """One look push toward place where the view is most degrees or more off it to the side: True while it turns."""
        if not self.risen(fw, tick):
            return True
        self.look_state()
        self.s["aligning"] = tick           # (Driver.moving leaves the view alone)
        yaw, pitch = self.view(fw)
        if self.look_judge(tick, yaw, pitch):
            return True
        want = math.degrees(math.atan2(place[1] - pos[1], place[0] - pos[0]))
        err = (want - yaw + 180.0) % 360.0 - 180.0
        if abs(err) < most:
            return False
        line, ticks = self.look_push("x", err, tick, yaw, pitch)
        self.send([line, "+%dt stick right 0 0" % ticks])
        return True

    def play(self, seconds, tick, reads, scripts, pos, fw):
        s = self.s
        if pos is None or fw is None:
            return
        if "origin" not in s:
            if seconds < s["play"] + 1.5:
                return
            s["origin"], s["fa"] = pos, math.atan2(fw[1], fw[0])
            self.log("%.1f s tick %d: the start's frame taken (world %.2f %.2f %.2f, facing %.1f degrees)" % (
                seconds, tick, pos[0], pos[1], pos[2], math.degrees(s["fa"])))
        if not s.get("fa_settled") and tick >= 15:
            # the unit's facing settles some ticks into the play (one run read -57.5 degrees from tick 17;
            # another 0 at ticks 2 and 3): its first reading from tick 15 on turns the frame (nothing
            # turns the view in the next level, so it is still the start's facing then)
            s["fa_settled"] = True
            a = math.atan2(fw[1], fw[0])
            if abs(a - s["fa"]) > 0.02:
                self.log("t%d the start's facing settled at %.1f degrees (taken at %.1f): the frame turned" % (
                    tick, math.degrees(a), math.degrees(s["fa"])))
                s["fa"] = a
        self.threads(tick, scripts, pos)
        self.extras(seconds, tick, reads, pos)
        if s.get("fifth"):
            self.platform(tick, reads, pos)
            self.deck(seconds, tick, pos)
        if s.get("seventh"):
            self.plate(tick, pos)
        self.kills(tick, reads, pos)
        self.pace(seconds, tick, pos, fw)
        self.look, self.now = Look.read(reads) if self.o["model"] else None, seconds
        self.look_held = floats(reads.get(LOOK_HELD), 2) or (0.0, 0.0)
        v = floats(reads.get(LOOK_VIEW), 2)
        s["view"] = None if v is None or self.look is None else (
            (math.degrees(v[0]) + 180.0) % 360.0 - 180.0, (math.degrees(v[1]) + 180.0) % 360.0 - 180.0)
        # a level set back: the game time 50 ticks or more below the highest seen
        if tick < s["max_tick"] - 50:
            before = len(s["passed"])
            s["passed"] = [g for g in s["passed"] if g[1] <= tick]
            s["goal"] = len(s["passed"])
            self.log("%.1f s: set back, game time %d to %d; %d waits passed before, %d now; goal %s; at %s" % (
                seconds, s["max_tick"], tick, before, len(s["passed"]), self.goals[s["goal"]], self.where(pos)))
            s["lost"] = s.get("lost", 0) + s["max_tick"] - tick
            lived, s["max_tick"] = s["max_tick"] - tick, tick
            s.pop("going_back", None)
            self.reset_walk()
            self.forget_later()
            # (a fight's ticks are the old game time's: only what its pushes taught is kept. A run,
            # set back 4,646 ticks in a fight, waited for a look push that would end at the old time and stood
            # 2,600 ticks without a line)
            if s.get("fight"):
                s["fight"] = dict((k, s["fight"][k]) for k in ("rate", "sign") if k in s["fight"])
            self.send(["+0 stick left 0 0", "+0 stick right 0 0"])
            # the set backs to this save so far (a save's restores begin within a few ticks of each other)
            saves = s.setdefault("saves", {})
            key = min(saves, key=lambda k: abs(k - tick)) if saves else None
            if key is None or abs(key - tick) > 60:
                key = tick
            saves[key] = saves.get(key, 0) + 1
            s["restored"] = {"tick": tick, "n": saves[key]}
            s["quick"] = s.get("quick", 0) + 1 if lived < QUICK and saves[key] > 1 else 0
            return
        s["max_tick"] = max(s["max_tick"], tick)
        if s.get("going_back"):
            if seconds - s["going_back"] < 15.0:
                return                          # (the pause screen is up: a drop would take the presses still to come)
            s.pop("going_back")
            self.log("%.1f s t%d: not set back in 15 s: the walk goes on" % (seconds, tick))
        # a script with its own next-level steps: the driver only counts the waits passed while they run, and
        # takes over 30 ticks after their end
        if s.get("fixed") is not None:
            passive = tick + s.get("lost", 0) < s["fixed"] + 30
        else:
            passive = False
            if tick < self.o["start_tick"]:
                return
        if passive != s.get("was_passive"):
            s["was_passive"] = passive
            self.log("%.1f s t%d: the driver %s at %s" % (
                seconds, tick, "only counts the waits (the script's own steps run)" if passive else "walks from here",
                self.where(pos)))
        if passive and tick - s.get("traced", -1000) >= 50:
            s["traced"] = tick
            self.log("t%d at %s" % (tick, self.where(pos)))
        if not s.get("goals15"):
            # (a game that was going when volume 15 came into GOALS: a goal 45 counted passed
            # within 60 ticks of goal 0 was script 341's wait for volume 15, and is taken back with what
            # followed it; otherwise volume 15 counts as passed with volume 0)
            s["goals15"] = True
            names = [g for g, _ in s["passed"]]
            if 0 in names and 15 not in names:
                i = names.index(0)
                if len(names) > i + 1 and s["passed"][i + 1][1] - s["passed"][i][1] <= 60:
                    del s["passed"][i + 1:]
                else:
                    s["passed"].insert(i + 1, (15, s["passed"][i][1]))
                s["goal"] = len(s["passed"])
                self.reset_walk()
                self.log("%.1f s t%d: volume 15 is a goal of its own now: %d waits passed, goal %s" % (
                    seconds, tick, len(s["passed"]), self.goals[s["goal"]]))
        goal = self.goals[s["goal"]]
        gb = box(reads, goal % FOURTH) if isinstance(goal, int) else None
        self.actors(seconds, tick, reads, pos, fw)
        # (the goals a script's state passes are counted before the shield's and the fight's rules: a run
        # fought through the samples in which script 344 stood at its last wave's count)
        if goal == 45 and not passive and s.get("threads", {}).get(341) == "f33,f21,f0":
            # script 341 past its last wave (global 24 set and cleared), the breach made, at its wait for
            # volume 16: volume 45 is no longer the way
            self.passed(seconds, tick, pos, "script 341 waits for volume 16: its waves are over")
            return
        if goal == 46 and not passive and s.get("threads", {}).get(344) == "f13,f21,f0":
            # script 344 (the same waves after volume 16, held at volume 46) at a top-level wait on an
            # equality: its last wave's count (global 24 just set; a run) or, after its spoken
            # lines and devices 415 and 416 unlocked, the structure's index 0 (volume 2)
            self.passed(seconds, tick, pos, "script 344 waits for the structure: its waves are over")
            return
        if goal == 43 and not passive and s.get("g24") and tick - s["passed"][-1][1] >= 30:
            # script 346 sets global 24 three ticks after the player is in volume 43 (scripts 341 and 344,
            # which set it before, have ended by the structure 0)
            self.passed(seconds, tick, pos, "global 24 set: script 346 is past volume 43")
            return
        if goal == 17 and not passive and s.get("g24") == 0 and tick - s["passed"][-1][1] >= 30:
            # script 349 clears global 24 as it leaves its wait for volume 17 (a run, the first in, was
            # driven off its floor again by the enemies there before the walk had counted it)
            self.passed(seconds, tick, pos, "global 24 clear again: script 349 is past volume 17")
            return
        if goal == 41 and not passive and tick - s["passed"][-1][1] >= 30 and \
                s.get("threads", {}).get(349) == "f6,f21,f0":
            # (the same for volume 41: script 349 stands at its wait for volume 40, the only one for a squad's
            # strength as well; a run was driven out again before the walk had counted it)
            self.passed(seconds, tick, pos, "script 349 waits for volume 40: volume 41's wait is over")
            return
        if goal == 40 and not passive and tick - s["passed"][-1][1] >= 30 and \
                s.get("threads", {}).get(349) == "f33,f21,f0":
            # script 349's wait for volume 40 is a wait for a squad's strength as well: once it stands at a
            # wait for one volume again (volume 39's), volume 40 is no longer the way
            self.passed(seconds, tick, pos, "script 349 waits for one volume: volume 40's wait is over")
            return
        told = None if passive or not s["passed"] or tick - s["passed"][-1][1] < 30 else self.told(goal)
        if told:
            self.passed(seconds, tick, pos, told)
            return
        # (not in the scene that puts the unit into the seventh level's flying vehicle: the pause does not open there, and the vehicle
        # drifted 45 up with nobody at its stick)
        ask = os.path.join(self.folder, "save-now") if self.folder and not passive and goal != "scene7" else None
        if ask and os.path.exists(ask):
            # (what is saved is the game's last checkpoint: the request waits for a new one, unless the file says "at once".
            # A run asked just past a hall fell back 3,900 ticks, into it)
            with open(ask) as f:
                fresh = 0 <= tick - (s.get("checkpoint") or 0) <= SAVE_AGE or f.read().strip() == "at once"
            if fresh:
                os.remove(ask)
                self.save(seconds, tick, pos)
                return
        if self.o["save_by"] and seconds >= max(self.o["save_by"], s.get("save_wait", 0)) and not passive and \
                not s.get("saved_by") and s.get("save_fails", 0) < 3:
            s["saved_by"] = True
            self.save(seconds, tick, pos)
            return
        if not passive and self.shut_in(seconds, tick, pos, goal):
            return
        if not passive and s.get("sixth") and self.fly(seconds, tick, pos):
            return
        if not passive and (s.get("seat") or s.get("unseat")) and self.unwanted(tick, reads, pos):
            return
        if not passive and (s.get("ride") or s.get("seat")) and self.ride(seconds, tick, reads, pos):
            return
        # a jump that has begun is let end: the fight and the retreat drop the steps still to come, the crouch in the
        # air among them (a run was 0.3 over the landing before volume 39 when a fight began, fell beside
        # it, and was never up again in the 2,300 ticks it had left)
        jump = s.get("pending") or {}
        if not passive and (jump.get("up") or jump.get("jump")) and \
                jump["t0"] <= tick < jump["t0"] + max(jump["n"] + 5, 50 if jump.get("up") else 0):
            return
        # (the top floor has no cover and five that come to arm's length: neither a stand after a set back nor a way back nor the
        # gun's fight there, each of which a run lost its unit by, fourteen times)
        if goal == "cut7" and not passive and pos[2] >= 91.0:
            self.cut7(seconds, tick, reads, pos, fw)
            return
        # within 2.5 of the box's middle the unit goes on in whatever its shield (two runs were
        # shot at volume 13's door, one 0.35 from the box, turning back or held there; k went on in, hit)
        # (at the box's height: a run, driven back under volume 17's floor, 3.0 below it, pushed there at
        # the way's places up on it, and its retreat never ended)
        # (and not where volume 17's doorway is held: a run, 2 from its middle, never went back)
        near = gb is not None and dxy(pos, centre(gb)) < 2.5 and -1.0 <= local(pos, gb)[2] <= gb[4][2] + 1.0 and not (
            goal == 17 and any(self.enemy(a[2]) and self.sees(a) and math.dist(a[3], pos) <= 7.0
                               for a in s.get("actors") or ()))
        # (a retreat with an enemy at the unit's side strikes at it first: a run went back with one
        # 0.4 away, hit all the way; once that fight is on it goes on until none is within step_away, 2.2: a run
        # turned to it and away again five times in 200 ticks as it stood 1.3 to 1.6 off, and struck no
        # blow.
        # That was 3.0 until a run stood before volume 4 with no shield for 220 ticks, until it was dead,
        # with two that fired at it from 2.5 to 2.8 away)
        side = self.o["step_away"] if (s.get("fight") or {}).get("on") else 1.5
        if not passive and not s.get("restored") and self.board(tick, reads, pos, fw):
            return
        # (no fight, no way back)
        walks = passive or self.rush(seconds, tick, pos, goal, gb) or self.refuge(seconds, tick, pos) or self.lure(tick, pos)
        if not walks and s.get("retreat") is not None and tick - s.get("hit_at", -10000) <= 100 and \
                any(self.enemy(a[2]) and math.dist(a[3], pos) <= side for a in s.get("actors") or ()) and \
                self.fight(seconds, tick, pos, fw, True):
            return
        if not walks and not near and self.shield(seconds, tick, pos, fw):
            # standing at the retreat's end and still hit there, an enemy in range: the fight from there
            # (a run, the door shut behind it inside volume 2, went back one place and stood
            # 800 ticks with an enemy 2.7 away, its shield and then its body falling to nothing)
            if s.get("retreat_stood") == tick and tick - s.get("hit_at", -10000) <= 100 and \
                    self.fight(seconds, tick, pos, fw, True):
                return
            self.fight_end(tick, "the shield is low")
            return
        walks = walks or not passive and "rush" in s                       # (begun just now, from a retreat's end)
        if not walks and self.fight(seconds, tick, pos, fw):
            return
        if not walks and self.take(tick, pos, fw):
            return
        if not walks and self.returning(tick, pos, fw):
            return
        s["fw_now"] = fw
        back = False if passive else self.restored(seconds, tick, pos)
        if back or back is None:
            if back:
                self.rest(fw, tick)
            return
        if not passive and self.both(seconds, tick, reads, pos):
            if s.get("later"):
                self.later_stop()
            else:
                self.rest(fw, tick)
            return
        if s.get("later"):
            self.later_walk(seconds, tick, reads, pos, fw, goal)
            return
        if goal in ("end", "end4", "end5", "end6", "end7"):
            return
        if goal == "cut7":
            self.cut7(seconds, tick, reads, pos, fw)
            return
        if goal == "down7":
            self.down7(seconds, tick, reads, pos, fw)
            return
        if s.get("seventh") and self.back7(seconds, tick, pos, goal, fw):
            return
        if s.get("sixth") and self.rooms6(seconds, tick, pos, goal, fw):
            return
        if not passive and self.fetch(tick, reads, pos):
            return
        if goal == "waves4":
            if s["globals"].get(43):
                self.passed(seconds, tick, pos, "global 43 set: script 377 has seen the unit in the yard")
            else:
                self.waves4(seconds, tick, pos, fw)
            return
        if goal == "gate4":
            if s["globals"].get(44) or (s.get("dev", {}).get(101) or 0.0) >= 0.9:
                self.passed(seconds, tick, pos, "the gate is open (device 101)")
            elif not self.look_at(self.unframe(GATE4), pos, fw, tick) and \
                    s.get("gate_said") != s["passed"][-1][1]:
                s["gate_said"] = s["passed"][-1][1]
                self.log("t%d the view on the gate from %s" % (tick, self.where(pos)))
            return
        if goal in ("platform5", "aboard5"):
            if goal == "platform5" and s["globals"].get(18):
                self.passed(seconds, tick, pos, "global 18 set: the platform has come to its last place")
            elif goal == "aboard5" and s["globals"].get(3):
                self.passed(seconds, tick, pos, "global 3 set: nobody is left on the platform")
            elif goal == "platform5" or not self.aboard(seconds, tick, pos, fw):
                self.stand_at(goal, WAIT5 if goal == "platform5" else LEDGE5, seconds, tick, pos, fw)
            return
        if goal == "device":
            since = tick - s["passed"][-1][1]
            v = reads.get(DEVICE_VALUE)
            value = struct.unpack("<2f", v)[0] if isinstance(v, (bytes, bytearray)) and len(v) == 8 else None
            if value is not None and s.get("device_seen") != round(value, 2):
                s["device_seen"] = round(value, 2)
                self.log("t%d device value %.2f" % (tick, value))
            if (value is not None and value <= 0.1 and since >= 300) or since >= 900:
                self.passed(seconds, tick, pos, "stood %d ticks, device value %s" % (
                    since, "%.2f" % value if value is not None else "unread"))
            return
        if goal == "last":
            # (the level's last group: script 380 ends the level when none of it is left)
            # (first off the lift by the known way, for 900 ticks at most)
            out, since = self.hints.get(goal), s["passed"][-1][1] if s["passed"] else tick
            if out and s.get("off_lift") != since and tick - since < 900:
                x, y = self.unframe(out[-1])
                z = s["origin"][2] + out[-1][2]
                if self.approach(goal, ((1.0, 0.0, 0.0), (0.0, 1.0, 0.0), (0.0, 0.0, 1.0), (x - 1.0, y - 1.0, z - 1.0),
                                        (2.0, 2.0, 2.0)), pos, fw, tick, seconds):
                    s["off_lift"] = since
                    self.reset_walk()
                return
            if not self.hunt(seconds, tick, pos, fw, 60.0):
                self.forget_spent(tick)
                self.rest(fw, tick)
            return
        if goal == 22 and gb is not None and not inside(pos, gb) and tick - s["passed"][-1][1] < 1500:
            if s.get("ride_said") != s["passed"][-1][1]:
                s["ride_said"] = s["passed"][-1][1]
                self.log("%.1f s t%d: on the lift to volume 22 at %s" % (seconds, tick, self.where(pos)))
            return
        if goal == 17 and not passive and self.head_of_stair(tick, pos, fw):
            return
        why = None if passive else self.hold(goal, tick)
        if why and goal == 21 and self.hunt(seconds, tick, pos, fw, 20.0 if tick - s["passed"][-1][1] < 1200 else 40.0):
            return
        if why and self.shelter(goal, tick, pos, fw):
            return
        if why and self.hold_walk(goal, pos):
            if s.get("hold_walks") != goal:
                s["hold_walks"] = goal
                self.log("t%d %s: the walk to before the door meanwhile, from %s" % (tick, why, self.where(pos)))
        elif not passive:
            if why != s.get("hold_said"):
                s["hold_said"] = why
                self.log("%.1f s t%d: %s at %s" % (seconds, tick, "standing before volume %s: %s" % (goal, why)
                                                  if why else "the wait before volume %s is over" % goal,
                                                  self.where(pos)))
                if why:
                    self.send(["+0 stick left 0 0"])
                    s.pop("pending", None)
            if why:
                self.rest(fw, tick)
                return
        if not passive and "search" in s and s["search"].get("goal") != goal:
            # (a search made for another goal, as when GOALS changes in a running game: walk afresh)
            self.reset_walk()
            self.log("t%d the goal is now volume %s: the walk begins again at %s" % (tick, goal, self.where(pos)))
        way = (goal, tuple(self.hints.get(goal) or ()))
        if not passive and s.get("walk_way") != way:
            if s.get("walk_way") is not None or "search" in s or "hint_i" in s:
                # (the known way changed in a running game, as when HINTS changes: walk it afresh)
                self.reset_walk()
                self.log("t%d the known way to volume %s is new: the walk begins again at %s" % (
                    tick, goal, self.where(pos)))
            s["walk_way"] = way
        if goal == 13 and not passive and self.stand13(seconds, tick, pos, fw):
            return
        if not passive and self.quiet(pos, fw, tick):
            return
        due = s.get("save_due")
        if due and not due[1] <= s["goal"] <= due[1] + SAVE_LATE:
            due = s["save_due"] = None
        if (due or str(goal) in self.o["save_at"].split(",")) and not passive and not why and \
                goal not in s.setdefault("saved_for", []):
            # 60 ticks after the way is open (the script saves the state as its last lines end)
            if s.get("save_from", (None,))[0] != goal or tick < s["save_from"][1]:
                s["save_from"] = (goal, tick)
            last = reads.get(CHECKPOINT)
            fresh = not isinstance(last, int) or not 0 < last <= tick or tick - last <= SAVE_AGE
            if tick - s["save_from"][1] >= 60 and fresh:
                s["saved_for"] += [goal] + ([due[0]] if due else [])
                s["save_due"] = None
                self.save(seconds, tick, pos)
                return
            if tick - s["save_from"][1] >= 60 and not due:
                s["save_due"] = (goal, s["goal"])
                self.log("t%d: no save before goal %s yet: the game's last checkpoint is of tick %d" % (
                    tick, goal, last))
        b = box(reads, goal % FOURTH)
        if b is None:
            return
        if passive:
            if inside(pos, b):
                if s.get("inside_since") is None:
                    s["inside_since"] = tick
                    self.log("%.1f s t%d: inside volume %s at %s (the script's own steps)" % (
                        seconds, tick, goal, self.where(pos)))
                ins = True
            else:
                if s.get("inside_since") is not None:
                    self.log("t%d: out of volume %s again at %s" % (tick, goal, self.where(pos)))
                s["inside_since"] = None
                ins = False
        else:
            ins = self.approach(goal, b, pos, fw, tick, seconds)
        if ins:
            ok = tick - s["inside_since"] >= DWELL.get(goal, 100)
            if goal == 15:
                # until script 341 is seen past its wait for this volume (it is woken some ticks after the
                # structure's switch), or 300 ticks inside
                ok = s.get("threads", {}).get(341) not in (None, "", "f33,f21,f0") or \
                    tick - s["inside_since"] >= 300
            if goal in (21, 26):
                # (until script 376 has left its wait for every player in the box, or 900 ticks)
                ok = ok and ("f5" not in (s.get("threads", {}).get(376) or "").split(",") or
                             tick - s["inside_since"] >= 900)
            if goal == 13:
                # volume 13's wait is a wait for script global 21 as well (script 335 sets it)
                if s.get("g21") is not None:
                    ok = ok and s["g21"] != 0
                else:
                    t12 = [g[1] for g in s["passed"] if g[0] == 12]
                    ok = ok and (not t12 or tick - t12[-1] >= 1500)
            if ok:
                self.passed(seconds, tick, pos, "inside %d ticks" % (tick - s["inside_since"]))

    def shut_in(self, seconds, tick, pos, goal):
        """Back to the last checkpoint from a place the unit does not come out of (PEN). True when it goes."""
        s = self.s
        p = s.get("pen")
        if not s.get("fourth") or s.get("later") or not isinstance(goal, int) or goal in NO_PEN or s.get("hold_said"):
            s.pop("pen", None)
            return False
        if not p or p["goal"] != goal or p["t0"] > tick:
            p = s["pen"] = {"goal": goal, "t0": tick, "box": [pos[0], pos[0], pos[1], pos[1]]}
        x = p["box"]
        x[:] = min(x[0], pos[0]), max(x[1], pos[0]), min(x[2], pos[1]), max(x[3], pos[1])
        if max(x[1] - x[0], x[3] - x[2]) > PEN:
            p.update(t0=tick, box=[pos[0], pos[0], pos[1], pos[1]])
        last, gone = s.get("checkpoint"), s.setdefault("sent_back", {})
        if tick - p["t0"] < PEN_TICKS or (s.get("fight") or {}).get("on") or gone.get(goal, 0) >= 2 or \
                not isinstance(last, int) or not 0 < last < p["t0"]:
            return False
        gone[goal] = gone.get(goal, 0) + 1
        s["going_back"] = seconds
        s.pop("pen")
        s.pop("pending", None)
        self.log("%.1f s t%d: %d ticks before volume %s within %.0f, at %s: back to the checkpoint of tick %d by the pause "
                 "screen (%d)" % (seconds, tick, PEN_TICKS, goal, PEN, self.where(pos), last, gone[goal]))
        self.send(["+0 drop", "+0 stick left 0 0", "+0 stick right 0 0"] + list(BACK_LINES))
        s["trigger"] = False
        return True

    def told(self, goal):
        """For the goals from volume 34 on: what the script that waits for one shows it waits for now, once
        that wait is over (the unit may have been driven out of the box again before the walk counted it), or
        None. A thread's frames are its innermost evaluators: f33 a wait for the player in a volume, f5 with f34
        one for every player in it, f18 and f16 counts and distances, f13 an equality."""
        if goal in TOLD4 and self.s.get("globals", {}).get(TOLD4[goal]):
            return "global %d set: that section's script is past its wait" % TOLD4[goal]
        th = self.s.get("threads", {})
        t369, t373, t376 = (th.get(n) or "" for n in (369, 373, 376))
        if goal == 34 and t369 == "f6,f21,f0":
            return "script 369 waits for volume 35: volume 34's wait is over"
        if goal == 35 and t369 in ("f0,s368,f0", "f13,f21,f0"):
            return "script 369 is past volume 35"
        if goal == 29 and t373.startswith("f18,"):
            return "script 373 waits for a group's strength: volume 29's wait is over"
        if goal == 26 and (self.s.get("dev", {}).get(410) or 0.0) >= 0.05:
            # (a run was down out of the box with the lift 33 ticks after it had stepped on)
            return "device 410, the lift, goes down"
        if goal == 21 and t376 in ("f13,f21,f0", "f585,f21,f0", "f33,f21,f0"):
            return "script 376 is past volume 21"
        if goal == 31 and (t376 == "f16,f21,f0" or "f5" in t376.split(",")):
            return "script 376 is past volume 31"
        if goal == "last" and (th.get(387) or "").split(",")[0] == "f0" and "s380" not in th[387].split(","):
            # (a sleep outside script 380. A run: 172 ticks after the group's last one fell. Its wait shows
            # as f326,f18,f21,f0 too, the frames being cut at four: a run took that for the end and stopped)
            return "script 387 is past script 380, the level's last group: the closing scene"
        return None

    def save(self, seconds, tick, pos):
        """The state to the profile: the pause screen (its last item of five is quit, src/pause_game.cpp) and
        the dialog's yes; the game then writes its last saved state (src/main_quit_and_bsp_switch.cpp's quit, which
        takes the state back to that save first). The presses are timed in seconds: a paused game makes no
        ticks."""
        s = self.s
        s["saved"] = tick
        s["saving"] = {"phase": "quit", "at": seconds, "out": 0, "tries": 1}
        self.reset_walk()
        self.log("%.1f s t%d: saving and quitting before goal %s at %s" % (
            seconds, tick, self.goals[s["goal"]], self.where(pos)))
        self.send(["+0 drop", "+0 stick left 0 0", "+0 stick right 0 0"] + list(QUIT_LINES))

    def saving(self, seconds, tick, prev, count, pos):
        """The quit, the menus back to the save, and its load. True while the walk must wait."""
        s = self.s
        v = s["saving"]
        there = isinstance(count, int) and count > 40
        if v["phase"] == "quit":
            v["out"] = 0 if there else v["out"] + 1
            if v["out"] >= 3:
                v.update(phase="menu", at=seconds)
                self.log("%.1f s: the level is left; the menus back to its save" % seconds)
                self.send(list(AGAIN_LINES))
            elif seconds - v["at"] > 90:
                # (a scene, say, in which the pause does not open: save_by's save is tried twice more)
                s.pop("saving")
                s.pop("saved_by", None)
                s["save_wait"], s["save_fails"] = seconds + 60, s.get("save_fails", 0) + 1
                self.log("%.1f s: the level was not left in 90 s: the pause closed and the walk goes on" % seconds)
                self.send(["+0 tap b-button", "+2 tap b-button", "+2 tap b-button"])
                return False
            return True
        if v["phase"] == "menu" and not there:
            if seconds - v["at"] > 240 and v["tries"] < 3:
                v.update(at=seconds, tries=v["tries"] + 1)
                self.log("%.1f s: no level after 240 s: the menus' presses again" % seconds)
                self.send(["+0 tap a-button", "+25 tap a-button"])
            return True
        if v["phase"] == "menu":
            v.update(phase="load", at=seconds)
            self.log("%.1f s: the level is loaded again (tick %s)" % (seconds, tick))
        if pos is None or tick is None or prev is None or not 200 < prev < tick < prev + 300:
            return True
        s.pop("saving")
        self.log("%.1f s: the save goes on (tick %d, left at %d) at %s" % (
            seconds, tick, s["saved"], self.where(pos)))
        return False

    def reset_walk(self):
        for k in ("pending", "search", "inside_since", "straight_fail", "stood", "climb", "hint_i", "hint_fail",
                  "hint_off", "fired", "fire_until", "fire_walks", "stand_walks", "stand_said", "detours",
                  "walk_way", "hint_restarts", "hold_said", "hold_open", "hint_line", "faced", "aims", "hunted", "foot",
                  "search_kept", "drops", "rejoin_bad", "hint_shut"):
            self.s.pop(k, None)

    def passed(self, seconds, tick, pos, note):
        s = self.s
        goal = self.goals[s["goal"]]
        s["passed"].append((goal, tick))
        s["goal"] += 1
        if "rush" in s and s["goal"] < len(self.goals) and self.goals[s["goal"]] in FIGHT_FOR:
            self.log("t%d the run is over: the way to volume %s is fought for" % (tick, self.goals[s["goal"]]))
            s.pop("rush")
            s.pop("rush_for", None)
        elif "rush" in s:
            s["rush"] = tick                # (a run that is on has its 900 ticks for the next volume again)
        self.reset_walk()
        if goal in (2, 32):
            # a door shuts behind the player here (devices 415 and 416 at the structure's switch, device 440
            # in the lock): no retreat back along the trail to it (a run died at the shut door)
            s.pop("trail", None)
            s.pop("trail_full", None)
        self.log("%.1f s t%d: goal %s done (%s) at %s; next %s" % (
            seconds, tick, goal, note, self.where(pos), self.goals[s["goal"]]))

    def hold(self, goal, tick):
        """A wait before the walk at a volume behind a door a script unlocks late: what is waited for, or
        None to walk. Volume 2: script 344 sets global 36 and unlocks device 416 only after its last wave's
        spoken lines, about 1,100 ticks after the count that passes goal 46 (a run pushed at the
        shut door for that long). Volume 17: script 346 unlocks devices 445 and 446 after its lines in volume
        42; they open when a unit comes near. With none of these read there is no wait."""
        s = self.s
        since = tick - s["passed"][-1][1] if s.get("passed") else 0
        dev = s.get("dev", {})
        if s.get("hold_open") == goal:
            return None
        if goal == 2:
            g36, d416 = s.get("g36"), dev.get(416)
            if g36 is None and d416 is None:
                return None
            if g36 or (d416 is not None and d416 >= 0.5) or since >= self.o["hold2_max"]:
                s["hold_open"] = goal
                return None
            return "global 36 not set, device 416 shut (%d of at most %d ticks)" % (since, self.o["hold2_max"])
        if goal == 17:
            doors = [dev.get(n) for n in (445, 446)]
            if all(v is None for v in doors):
                return None
            if any(v is not None and v >= 0.1 for v in doors) or since >= self.o["hold17_max"]:
                s["hold_open"] = goal
                return None
            return "devices 445 and 446 shut (%d of at most %d ticks)" % (since, self.o["hold17_max"])
        if goal == 21:
            # device 424 opens once a group of script 373's squads is down to 0.35 of its strength
            d424 = dev.get(424)
            if d424 is None or d424 >= 0.5:
                s["hold_open"] = goal
                return None
            return "device 424 shut (%d ticks)" % since
        if goal == 2061:
            # (the fifth level's deck: script 298 unlocks the doors 106 and 107 once 287 has set global 33, some time after
            # 291 has seen the unit in 31 and 33)
            g33 = s.get("globals", {}).get(33)
            if g33 is None or g33 or since >= 6000:
                s["hold_open"] = goal
                return None
            return "global 33 not set, the doors shut (%d of at most 6000 ticks)" % (since - since % 600)
        if goal == 2032:
            # (the door 105 behind volume 29: script 299 opens it once 301 has set global 26, and 324 wakes that one when the
            # hall's two groups are dead, or after 316's 3,600 ticks for the first of them, some 2,370 for those a flyer
            # brings and 1,270 of its own. A run stood 6,200 ticks before it; another lost three lives at it)
            g26 = s.get("globals", {}).get(26)
            if g26 is None or g26 or since >= 9000:
                s["hold_open"] = goal
                return None
            return "global 26 not set, the door shut (%d of at most 9000 ticks)" % (since - since % 600)
        return None

    def shelter(self, goal, tick, pos, fw):
        """During a wait: to the place in cover the goal has (SHELTER), and again after a fight has moved the unit off it. True
        while it walks there; after twelve pushes that did not bring it there it stands where it is for 300 ticks."""
        s, way = self.s, SHELTER.get(goal)
        if not way or "origin" not in s:
            return False
        at = self.frame(pos)
        c = s.get("shelter")
        if c is None or c["goal"] != goal or c["tick"] > tick or tick - c["tick"] > 700:
            c = s["shelter"] = {"goal": goal, "tick": tick, "i": 0 if dxy(at, way[-1]) > 1.0 else len(way) - 1, "n": 0}
        while c["i"] < len(way) and dxy(at, way[c["i"]]) <= 0.35:
            c["i"] += 1
        if c["i"] >= len(way):
            if dxy(at, way[-1]) > 0.8:
                s.pop("shelter")            # (a fight since)
            return False
        if c["n"] >= 12:
            return False
        pend = s.get("pending")
        if pend and tick < pend["t0"] + pend["n"] + 5:
            return True
        c["n"], q = c["n"] + 1, way[c["i"]]
        s.pop("pending", None)
        if c["n"] == 1:
            self.log("t%d to the cover at (%.1f, %.1f) for the wait before volume %s, from %s" % (tick, *way[-1][:2], goal, self.where(pos)))
        self.push(pos, fw, self.unframe(q) + (q[2] + s["origin"][2],), max(4, min(40, int(dxy(at, q) / SPEED) + 2)), tick, "away")
        return True

    def hold_walk(self, goal, pos):
        """Whether the walk goes on during the wait before volume 2: along the known way as far as the foot of
        the ramp before the door (1.6 below the walk the ramp leaves), not by a search. Runs stood
        900 to 1,300 ticks where the last wave had ended, with 25 to walk still before them."""
        s = self.s
        if goal not in (2, 21) or not self.hints.get(goal) or not self.o["hints"] or s.get("hint_off"):
            return False
        if goal == 21:                      # (as far as the door: the way's last place is past it)
            return "search" not in s and s.get("hint_i", 0) < len(self.hints[goal]) - 1
        if s.get("search", {}).get("goal") == goal:
            return False
        return self.frame(pos)[2] > -5.7

    def early(self):
        """Whether the last lives from one save were each lost within QUICK ticks: then the unit does not stand after a set
        back, and fights from as far as FAR, before the first hit; every fourth such life goes by the old rule. (A run
        lost its life 54 times in a row on a save made in the view of two that shoot from 11 off: it stood 130
        ticks for its shield, was hit there, and walked on toward them, nobody within its fights' 9.)"""
        n = self.s.get("quick", 0)
        return n >= 2 and n % 4 != 1

    def restored(self, seconds, tick, pos):
        """After a saved state is restored (a set back): the unit stands until its shield is full (at most
        restore_full ticks), and restore_stand ticks more for each earlier set back to the same save (a run
        was killed seven times soon after two saves, walking on at once each time), unless its
        shield falls under 0.7 while it stands. True while it stands. Not on a way where nobody is fought (DASH below 0):
        four came up and struck a unit that stood so in the seventh level's core, twice."""
        s = self.s
        r = s.get("restored")
        if not r:
            return False
        if "goal" in s and DASH.get(self.goals[s["goal"]], (0.0,))[0] < 0.0:
            s.pop("restored")
            return False
        vit = s.get("vit_now")
        since = tick - r["tick"]
        stand = 0 if self.early() else self.o["restore_stand"] * min(1, r["n"] - 1)
        shield = vit[3] if vit else 1.0
        low = r.get("stood") and shield < 0.7
        if not low and (since < stand or (shield < 0.99 and since < max(stand, self.o["restore_full"]))):
            if not r.get("stood"):
                r["stood"] = True
                self.log("%.1f s t%d: set back %d of this save: standing %d ticks, and until the shield (%.2f) "
                         "is full, at %s" % (seconds, tick, r["n"], stand, shield, self.where(pos)))
            return True
        if r.get("stood") and not r.get("said"):
            r["said"] = True
            self.log("%.1f s t%d: stood %d ticks after the set back, shield %.2f%s: the walk goes on" % (
                seconds, tick, since, shield, " and falling" if low else ""))
        if r["n"] >= 2 and s.get("hit_by") and r.get("turned", 0) < 8 and not low:
            fw = s["fw_now"]
            if not self.risen(fw, tick):
                return None
            yaw, pitch = self.view(fw)
            if self.look_judge(tick, yaw, pitch):
                return None
            want = math.degrees(math.atan2(s["hit_by"][1] - pos[1], s["hit_by"][0] - pos[0]))
            err = (want - yaw + 180.0) % 360.0 - 180.0
            if abs(err) >= 12.0:
                r["turned"] = r.get("turned", 0) + 1
                line, ticks = self.look_push("x", err, tick, yaw, pitch)
                self.send([line, "+%dt stick right 0 0" % ticks])
                return None
            self.log("t%d the view at where the one stood that hit the unit, %s" % (tick, self.where(s["hit_by"])))
        s.pop("restored", None)
        return False

    def fires_on(self, tick, before):
        """The weapon in hand fires on with the trigger let go: its rounds go down in four samples in a row, 60 ticks and
        more after the last line for the trigger. One pull ends it. (A run walked from tick 21,223 to 21,874
        with 239 rounds going out at nothing: a batch of lines made late, which from_now mends. This is the guard.)"""
        s, now = self.s, (self.s.get("rounds") or (None,))[0]
        less = before[0] - now if before and None not in (before[0], now) else 0
        if s.get("trigger") or not 0 < less <= 20 or not tick - 2000 < s.get("pulled_at", tick) <= tick - 60:
            s["on"] = 0
            return
        s["on"] = s.get("on", 0) + 1
        if s["on"] >= 4:
            s["on"] = 0
            self.log("t%d the weapon fires on by itself, %d ticks after the trigger's last line, %d rounds left: one pull "
                     "to end it" % (tick, tick - s["pulled_at"], now))
            self.send(["+0 press right-trigger 3t"])

    def blade(self, tick, reads):
        """Whether the weapon in hand is a blade: it fires from a charge, and four pulls of the trigger have spent none of it.
        The other weapon then, wherever that has anything left. (The sixth level begins with one in hand: a run
        pulled its trigger 60 times at enemies 2 to 5 off, and only its grenades did anything.)"""
        s = self.s
        if s.get("weapon") is None or not s.get("sixth"):   # (a run's energy gun on the platform was taken for one, too)
            return
        slot = reads[HELD] & 0xff
        spent = f1(reads.get(weapon_specs(slot)[2]))
        if s.get("seventh") and isinstance(reads.get(BLADE_TYPE), int) and reads.get(magazine_specs(slot)[0]) == reads[BLADE_TYPE] and \
                s.get("blades") != [s["weapon"]]:
            s["blades"] = [s["weapon"]]                 # (known by its kind, whatever its charge does)
        was = s.get("charge")
        if not was or was[0] != s["weapon"] or was[1] != spent or was[2] > s.get("pulls", 0):
            s["charge"] = [s["weapon"], spent, s.get("pulls", 0)]
        elif s.get("energy") and spent == 0.0 and s.get("pulls", 0) - was[2] >= 4 and not s.get("blades"):
            # (only one is ever taken for a blade, and none that has spent something: a gun too hot to fire spends nothing for
            # a while, and a run, both of its weapons taken for blades, changed them every 60 ticks)
            s["blades"] = [s["weapon"]]
            self.log("t%d the weapon in hand is a blade: four pulls and nothing spent of its charge (%s)" % (
                tick, "-" if spent is None else "%.2f" % spent))
        if s["weapon"] in s.get("blades", ())[:1] and (s["rounds"][1] or 0) > 2 and not 0 <= tick - s.get("swapped", -1000) < 150 and \
                not s.get("take") and not s.get("seat") and not 0 <= tick - s.get("cutting", -1000) < 60:
            s["swapped"] = tick                     # (the change shows some 60 ticks later: pressed again then it is undone)
            self.send(["+0 press y-button 4t"])

    def actors(self, seconds, tick, reads, pos, fw):
        """The game's actors, where they are read (ACTORS_WATCHED records): those in use with a unit, as
        (record, squad, team, place). Kept in s["actors"] with the player's team; to the log, every 150
        ticks and whenever the shield has fallen since the last sample, the count by team and the nearest
        six within 30: squad, team, distance, bearing from the unit's facing (left is positive), height
        over the unit, and its place in the start's frame: where the others walk is floor."""
        s = self.s
        own = reads.get(TEAM)
        got = []
        for i in range(ACTORS_WATCHED):
            sp = actor_specs(i)
            if not reads.get(sp[0]):
                continue
            place, team, squad = f3(reads.get(sp[3])), reads.get(sp[4]), reads.get(sp[2])
            if place is None or not isinstance(team, int) or any(math.isnan(x) or abs(x) > 1e5 for x in place):
                continue
            vit = f4(reads.get(sp[5]))
            if vit is not None and any(math.isnan(x) or abs(x) > 1e5 for x in vit):
                vit = None
            got.append((i, squad & 0xffff if isinstance(squad, int) else None, team & 0xffff, place, sight(reads, i),
                        vit[2] + vit[3] if vit else None))
        s["actors"] = got
        if any(self.enemy(a[2]) and self.sees(a) and math.dist(a[3], pos) <= 12.0 for a in got):
            s["seen_at"] = tick
        before, s["rounds"], s["weapon"] = s.get("rounds"), rounds(reads, (s.get("blades") or (None,))[0]), weapon_held(reads)
        if s["weapon"] is not None and s["weapon"] != s.get("weapon_said"):
            slot = reads[HELD] & 0xff
            s["weapon_said"], spent = s["weapon"], f1(reads.get(weapon_specs(slot)[2]))
            s["energy"] = bool(charged(reads, slot))
            self.log("t%d another weapon in hand: rounds %s and %s, %s, of its charge spent %s" % ((tick,) + s["rounds"] + (
                "it fires from a charge" if s["energy"] else "it has a magazine", "-" if spent is None else "%.2f" % spent)))
        self.blade(tick, reads)
        held = reads.get(GRENADES)
        s["grenades"] = tuple(b if b < 128 else 0 for b in struct.pack("<H", held & 0xffff)) if isinstance(held, int) else None
        if s.get("fifth") and "blast" not in s and s["rounds"][0] is not None and not s.get("energy"):
            # (from a kept save: one so short of rounds is held for one that bursts)
            s["blast"] = s["weapon"] if 0 < s["rounds"][0] <= 8 else -1
        if before and None not in before + s["rounds"] and any(abs(a - b) > 20 for a, b in zip(before, s["rounds"])):
            self.log("t%d the rounds read %d and %d (%d and %d the sample before)" % ((tick,) + s["rounds"] + before))
        self.fires_on(tick, before)
        s["team"] = own & 0xffff if isinstance(own, int) else None
        vit = s.get("vit_now")
        # (any drop of the shield is a hit, and of the body too: one of 0.02 of the shield or less was once
        # none, and with the shield gone nothing was. A run stood 700 ticks at a retreat's end, 213 rounds in hand, as
        # small shots took its shield from 0.25 to nothing and then its body, and never turned to fight)
        was, now = s.get("actors_vit"), (vit[2], vit[3]) if vit is not None else None
        fell = was is not None and now is not None and (now[1] < was[1] - 0.002 or now[0] < was[0] - 0.002)
        much = fell and now[1] < was[1] - 0.02
        if now is not None:
            s["actors_vit"] = now
        if fell:
            s["hit_at"] = tick
            by = sorted((math.dist(a[3], pos), a[3]) for a in got if self.enemy(a[2]) and self.sees(a))
            if by:
                s["hit_by"] = by[0][1]
        if not got or not (much or tick - s.get("actors_at", -1000) >= 150):
            return got
        s["actors_at"] = tick
        teams = {}
        for a in got:
            teams[a[2]] = teams.get(a[2], 0) + 1
        fa = math.atan2(fw[1], fw[0])
        near = sorted((math.dist(a[3], pos), a) for a in got)
        words = []
        for d, a in near[:6]:
            if d > 30:
                break
            bearing = math.degrees(math.atan2(a[3][1] - pos[1], a[3][0] - pos[0]) - fa)
            bearing = (bearing + 180.0) % 360.0 - 180.0
            words.append("squad %s team %d %.1f away at %+.0f degrees, %+.1f high, sight %s, at %s" % (
                a[1], a[2], d, bearing, a[3][2] - pos[2], "-" if a[4] is None else a[4], self.where(a[3])))
        self.log("t%d actors%s: %d read (own team %s; by team %s)%s" % (
            tick, " as the shield falls" if much else "", len(got), s["team"],
            ", ".join("%d: %d" % (t, n) for t, n in sorted(teams.items())),
            "; nearest: " + "; ".join(words) if words else ""))
        return got

    def thread_times(self):
        """{thread: (seconds it ran, seconds it was ready and had no processor)} of the run's process, from the
        kernel's schedstat files, or None."""
        got = {}
        try:
            folder = "/proc/%d/task" % self.pid
            for name in os.listdir(folder):
                with open(os.path.join(folder, name, "schedstat")) as f:
                    w = f.read().split()
                got[name] = (int(w[0]) * 1e-9, int(w[1]) * 1e-9)
        except (OSError, TypeError, ValueError, IndexError):
            return got or None
        return got

    def slow_view(self, seconds, tick, rate, pos, fw):
        """Before a slow view is turned away: its place and direction to the
        log and the threads' times, and the same times again 20 seconds later: whether the drawing works all that
        time or waits for a processor. True once both are read, or cannot be."""
        s = self.s
        v = s.get("slow")
        if v and seconds - v["at"] > 60.0:
            v = s.pop("slow") and None
        if v is None:
            now = self.thread_times() if self.pid else None
            if not now or pos is None:
                return True
            s["slow"] = {"at": seconds, "times": now}
            self.log("%.1f s t%d: a slow view, %.1f ticks a second: at world (%.2f %.2f %.2f), facing %.1f degrees "
                     "round, %.1f up; its threads' times are read again in 20 s" % (
                         (seconds, tick, rate) + tuple(pos) + self.view(fw)))
            return False
        if seconds - v["at"] < 20.0:
            return False
        s.pop("slow")
        now, long = self.thread_times() or {}, seconds - v["at"]
        rows = sorted(((now[k][0] - v["times"][k][0], now[k][1] - v["times"][k][1]) for k in now if k in v["times"]),
                      reverse=True)
        busy = [r for r in rows if r[0] + r[1] > 0.02 * long]
        self.log("%.1f s: over %.1f s of it %d of %d threads were busy; together they ran %.1f s and waited %.1f s for "
                 "a processor; the busiest (ran, waited): %s" % (
                     seconds, long, len(busy), len(rows), sum(r[0] for r in rows), sum(r[1] for r in rows),
                     ", ".join("%.1f %.1f" % r for r in busy[:6])))
        return True

    def pace(self, seconds, tick, pos=None, fw=None):
        """A view that costs the graphics device seconds a frame is turned away: when the game's ticks over
        the last 20 seconds of the run fall under pace_low a second (and no fight is on), a look push of 12
        ticks to the right at three quarters, at most one every 30 seconds. (a run, its view left
        by a fight on the trees in the middle of the room past volume 8, seen from the landing: 10 to 24
        frames in 30 seconds and under a tick a second for 180 seconds, against 159 frames once the view was
        turned away by hand.)"""
        s = self.s
        h = s.setdefault("pace", [])
        if h and tick < h[-1][1]:
            del h[:]        # (set back: ticks lost are no slow view; a run turned to one that was none)
        h.append((seconds, tick))
        while h and h[0][0] < seconds - 20.0:
            h.pop(0)
        if len(h) < 5 or seconds - h[0][0] < 15.0 or (s.get("fight") or {}).get("on"):
            return False
        rate = (tick - h[0][1]) / (seconds - h[0][0])
        # (with the view on the floor, or kept the way the walk goes, only a crawl under one tick a second: on a
        # loaded machine a run turned away and back again all the way down the ramp)
        low = min(1.0, self.o["pace_low"]) if s.get("rested") or self.past(self.o["face"]) else self.o["pace_low"]
        if not 0.0 <= rate < low or seconds - s.get("pace_turned", -1e9) < 30.0:
            return False
        if not self.slow_view(seconds, tick, rate, pos, fw):
            return False
        s["pace_turned"] = seconds
        self.send(["+0 stick right 0.75 0", "+12t stick right 0 0"])
        self.log("%.1f s t%d: the game's pace is %.1f ticks a second: the view turned away to the right" % (
            seconds, tick, rate))
        return True

    def kills(self, tick, reads, pos):
        """The volumes that kill, kept in s["kill"] as (volume, box) while their bits are clear (a search keeps
        out of them); to the log, those the level has and those on, when either changes."""
        s = self.s
        have, on = [], []
        count = reads.get(VOLUMES)
        for n in range(min(VOLUME_COUNT_WATCHED, count) if isinstance(count, int) else VOLUME_COUNT_WATCHED):
            k = reads.get(kill_spec(n))
            if not isinstance(k, int) or not 0 <= k < 32 * len(KILL_BITS):
                continue
            word = reads.get(KILL_BITS[k >> 5])
            b = box(reads, n)
            if b is None:
                continue
            have.append(n)
            if isinstance(word, int) and not word >> (k & 31) & 1:
                on.append((n, b))
        now = (tuple(have), tuple(n for n, _ in on))
        if have and s.get("kill_said") != now:
            s["kill_said"] = now
            self.log("t%d volumes that kill: %s; on now: %s" % (
                tick, "; ".join("%d (middle %s, %.1f by %.1f by %.1f)" % ((n, self.where(centre(box(reads, n)))) +
                                                                       tuple(box(reads, n)[4])) for n in have),
                ", ".join(str(n) for n, _ in on) or "none"))
        s["kill"] = on

    # ---- the look stick

    def ticks_a_second(self):
        """The game's pace over the last four seconds of the run or over the last one, the quicker of the two (once a
        stall is over the last second tells); pace keeps the samples' ticks. 8 unread."""
        kept, got = self.s.get("pace") or (), []
        for back in (4.0, 1.0):
            h = [x for x in kept if x[0] >= kept[-1][0] - back]
            if len(h) >= 2 and h[-1][0] - h[0][0] >= 0.5 and h[-1][1] > h[0][1]:
                got.append((h[-1][1] - h[0][1]) / (h[-1][0] - h[0][0]))
        return max(got) if got else 8.0

    def forget_later(self):
        """The marks of the later game time dropped, once the level is set back. (one left holds its rule until
        the clock has caught up. A run fired a dry weapon for 400 ticks after a set back, the other with 144 rounds, for
        the change before it.)"""
        for k in ("retreat", "trail", "trail_full", "retreat_back", "return", "return_last", "return_stuck",
                  "return_from", "hit_at", "actors_at", "going", "moving_at", "swapped", "threw", "aligning", "rushed", "rose", "low_at"):
            self.s.pop(k, None)

    def running_pace(self):
        """The game's pace while it runs, for the aim: over the last six samples' steps under a second long in which it
        made more than 3 ticks a second; 8 at the least. (Over a stall of 5 to 7 seconds the other pace reads 1 or 2,
        and a push for so many ticks lasted seconds.)"""
        h = (self.s.get("pace") or ())[-24:]
        steps = [(b[0] - a[0], b[1] - a[1]) for a, b in zip(h, h[1:])]
        steps = [(t, n) for t, n in steps if 0.0 < t < 1.0 and n > 3.0 * t][-6:]
        return max(8.0, sum(n for _, n in steps) / sum(t for t, _ in steps)) if steps else self.ticks_a_second()

    def stalled(self, since):
        """Whether the game stood for a while since that tick: two samples 0.6 s apart or more with under 8 ticks a
        second between them, at a game whose samples (their median) are twice as quick. The view turns by time, not by
        ticks, so a look push over such a gap says nothing of what a tick turns (8 ticks over 5 seconds
        turned a run's view 181 degrees, and the rate learned from it cut each turn after it to an eighth, 110 ticks
        for 85 degrees)."""
        h = self.s.get("pace") or ()
        steps = [(b[1], b[0] - a[0], (b[1] - a[1]) / (b[0] - a[0])) for a, b in zip(h, h[1:]) if b[0] > a[0]]
        return any(to >= since and long >= 0.6 and rate < 8.0 for to, long, rate in steps) and \
            sorted(rate for _, _, rate in steps)[len(steps) // 2] >= 16.0

    @staticmethod
    def view(fw):
        """The unit's facing as (degrees round, degrees up)."""
        return (math.degrees(math.atan2(fw[1], fw[0])),
                math.degrees(math.atan2(fw[2], math.hypot(fw[0], fw[1]) or 1.0)))

    def look_state(self):
        """What the look pushes have taught (kept in the fight's state): the degrees a tick for each
        deflection, a push of more than 8 ticks ("long") apart, and the stick's signs. (The first
        fights: half deflection turned the view 1.2 to 2.3 degrees a tick, full deflection 10 to 21 after its
        first ticks, too fast for a push a sample: three quarters at most.)"""
        f = self.s.setdefault("fight", {})
        rate = f.setdefault("rate", {})
        for k, v in (("x0.75", 3.5), ("x0.5", 1.5), ("y0.5", 0.6), ("xlong", 5.0)):
            rate.setdefault(k, v)
        f.setdefault("sign", {"x": -1.0, "y": 1.0})
        return f

    def look_both(self, ex, ey, tick, yaw, pitch):
        """A push of the look stick by the game's own rule that turns the view ex degrees to the side and ey up at once,
        as (its line, its ticks); look_judge says when it is over."""
        f, pace = self.look_state(), self.ticks_a_second()
        _, seconds = self.look.push(ex, ey, 4.0 / pace, self.look_held)
        ticks = max(1, int(math.ceil(seconds * pace - 0.05)))
        v = [math.copysign(self.look.deflection(k, abs(e), ticks / pace, self.look_held[k]), e) if abs(e) > 0.05 else 0.0
             for k, e in enumerate((ex, ey))]
        x, y = self.look.stick(-v[0], v[1])
        axis, err = ("x", ex) if abs(ex) >= abs(ey) else ("y", ey)
        f["push"] = {"t0": tick, "n": ticks, "axis": axis, "defl": max(abs(x), abs(y)), "sent": x if axis == "x" else y,
                     "want": err, "yaw": yaw, "pitch": pitch, "key": "rule", "wide": abs(err) > 50.0}
        f["pushes"] = f.get("pushes", 0) + 1
        return "+0 stick right %.3f %.3f" % (x, y), ticks

    def look_push(self, axis, err, tick, yaw, pitch):
        """A push of the look stick that turns the view err degrees on that axis, as (its line, its ticks):
        half deflection, or three quarters over 50 degrees to the side and where half would be too slow, or full
        over 70 at a quick pace. A push over 50 degrees lasts up to turn_most ticks (or 1.5 s), for four fifths
        of the turn wanted, and look_judge ends it early when a sample reads the view near its end (the
        pushes of 8 ticks at most took 235 ticks over a turn of 173 degrees, one push every 11 to 18 ticks)."""
        if self.look is not None:
            return self.look_both(err if axis == "x" else 0.0, err if axis == "y" else 0.0, tick, yaw, pitch)
        f = self.look_state()
        # (the view turns by time, not by ticks, so a push of so many ticks turns it the farther the slower the
        # game goes: the slowest runs turned 7 to 11 degrees with one tick at half deflection where 5
        # were wanted, past the target and back again; and at the console's 30 ticks a second 8 ticks turn 2 or
        # 3. So a push may last 0.4 s of the game's pace, and one tick too much is made at less deflection)
        pace = self.ticks_a_second()
        most = max(8, int(0.4 * pace))
        # (and where half deflection would not turn 0.6 of the way in that time it is three quarters too: at 24
        # to 28 ticks a second half turned the view 0.3 degrees a tick and three quarters 1.4, and the first
        # fights of the quick runs had 102 of 123 pushes to the side turn less than half of what was
        # wanted, and two bursts a fight)
        # (at 16 ticks a second or more, with a sample every 6 or so, a push over 25 degrees is one long one too, let go
        # nearer its end: in short ones a run took 100 ticks over 46 degrees, a quarter of its shield)
        wide = axis == "x" and abs(err) > (25.0 if pace >= 16.0 else 50.0)
        defl = 0.75 if wide or f["rate"][axis + "0.5"] * most < 0.6 * abs(err) else 0.5
        key = axis + str(defl)
        if defl == 0.5 and f["rate"][key] > 1.4 * abs(err):
            defl, key = self.o["fine"] or defl, axis + "fine" if self.o["fine"] else key
            f["rate"].setdefault(key, 0.4 * f["rate"][axis + "0.5"])
        rate = f["rate"].setdefault(key, f["rate"].get("ytilt", 4.0))
        if defl == 0.75 and axis == "x":
            rate = min(rate, 1.5 * f["rate"]["xlong"])
        ticks = max(1, min(most, int(abs(err) / rate + 0.5)))
        if wide:
            # (at a quick pace a turn over 70 degrees goes at full deflection: three quarters turned 36 degrees a
            # second, and a run was killed with one 1.3 away that it never got to face)
            full = pace > 12.0 and abs(err) > 70.0
            if full:
                f["rate"].setdefault("xfull", 2.0 * f["rate"]["xlong"])
            longest = max(int(self.o["turn_most"]), int(1.5 * pace))
            # (three quarters held on turn no more than 2.5 times as much a tick as in a short push, full not 6)
            quick = min(f["rate"]["xfull"], 6.0 * f["rate"]["x0.75"]) if full else \
                min(f["rate"]["xlong"], 2.5 * f["rate"]["x0.75"])
            long = max(1, min(longest, int(0.8 * abs(err) / quick + 0.5)))
            if full:
                defl, key, ticks = 1.0, "xfull", long
            elif long > most:
                key, ticks = "xlong", long
        sent = f["sign"][axis] * defl * (1.0 if err > 0 else -1.0)
        f["push"] = {"t0": tick, "n": ticks, "axis": axis, "defl": defl, "sent": sent, "want": err, "yaw": yaw,
                     "pitch": pitch, "key": key, "wide": abs(err) > 50.0, "early": 15.0 if pace < 16.0 else 8.0}
        f["pushes"] = f.get("pushes", 0) + 1
        return ("+0 stick right %.2f 0" % sent if axis == "x" else "+0 stick right 0 %.2f" % sent), ticks

    def look_judge(self, tick, yaw, pitch):
        """The look push made last: True while it goes on. Once it has ended, what it turned the view, for
        the rate of its deflection and the stick's sign. A long push is watched while it goes on: once the
        view is within 15 degrees of what was wanted, or past it, the stick is let go at once."""
        f = self.look_state()
        lp = f.get("push")
        if not lp:
            return False
        if lp["t0"] > tick:                 # (a push of a later game time, the level set back since)
            f.pop("push")
            return False
        over = tick >= lp["t0"] + lp["n"] + 2
        turned = ((yaw - lp["yaw"] + 180.0) % 360.0 - 180.0) if lp["axis"] == "x" else pitch - lp["pitch"]
        way = 1.0 if lp["want"] > 0 else -1.0
        key, ticks = lp.get("key", lp["axis"] + str(lp["defl"])), lp["n"]
        if key in ("xlong", "xfull"):
            # a wide turn may go past the back: what reads as 40 degrees or more the other way is that
            if turned * way < -40.0:
                turned += 360.0 * way
            if not over:
                early = lp.get("early", 15.0) if key == "xlong" else 15.0 + 2.0 * f["rate"][key]
                if tick <= lp["t0"] + 1 or abs(lp["want"]) - turned * way > early:
                    return True
                # (the drop takes the release of a step back with it: that stick is let go too)
                self.send(["+0 drop", "+0 stick right 0 0", "+0 stick left 0 0"])
                f.pop("step", None)
                ticks = tick - lp["t0"]
        elif not over:
            return True
        if abs(turned) >= 0.5 and abs(turned) <= (330.0 if key in ("xlong", "xfull") else 150.0) and key in f["rate"]:
            if (turned > 0) != (lp["want"] > 0) and lp["axis"] == "y" and abs(turned) < 5.0:
                pass                        # (the weapon's kick and the ground's slope turn it this much)
            elif (turned > 0) != (lp["want"] > 0):
                # (judged by the pushes at targets within 50 degrees only: a wide turn that goes past the
                # back reads as a turn the other way)
                f["wrong"] = f.get("wrong", 0) + (0 if lp.get("wide") else 1)
                if f["wrong"] >= 2:
                    f["sign"][lp["axis"]] = -f["sign"][lp["axis"]]
                    f["wrong"] = 0
                    self.log("t%d two look pushes went the other way: the %s sign is now %+.0f" % (
                        tick, "side" if lp["axis"] == "x" else "up", f["sign"][lp["axis"]]))
            elif self.stalled(lp["t0"]):
                pass
            else:
                f["wrong"] = 0
                f["rate"][key] = min(15.0, max(0.2, 0.5 * f["rate"][key] + 0.5 * abs(turned) / ticks))
        self.log("t%d look push %s %+.2f for %d ticks turned %+.1f degrees (wanted %+.1f)%s" % (
            tick, lp["axis"], lp["sent"], ticks, turned, lp["want"], "" if over else ", ended early"))
        f.pop("push")
        return False

    def tilt(self, want, fw, tick):
        """The view up or down to about the pitch want, by timed pushes of the look stick at three quarters
        whose turn a tick is learned from each (at most five). True while it turns. At full deflection the
        view went from one stop to the other, 170 degrees, in 12 ticks at 2.5 to 5 ticks a second;
        at 24 to 28 three quarters turned it 0.4 a tick, so where a push would last over 20 ticks
        it is made at full deflection, its rate learned apart."""
        s = self.s
        pitch = self.view(fw)[1]
        t = s.get("tilt")
        if t and t["t0"] > tick:
            t = s.pop("tilt") and None
        if t and tick < t["t0"] + t["n"] + 2:
            return True
        if self.look is not None:
            if abs(pitch - want) <= 10.0 or (t and t["k"] >= 5):
                if s.pop("tilt", None):
                    self.log("t%d the view tilted from %.0f to %.0f degrees (wanted %.0f) in %d ticks and %d pushes" % (
                        tick, t["from"], pitch, want, tick - t["since"], t["k"]))
                return False
            line, n = self.look_both(0.0, want - pitch, tick, *self.view(fw))
            self.look_state().pop("push", None)
            s["tilt"] = {"t0": tick, "n": n, "at": pitch, "from": t["from"] if t else pitch,
                         "since": t["since"] if t else tick, "k": t["k"] + 1 if t else 1}
            self.send([line, "+%dt stick right 0 0" % n])
            return True
        rates = self.look_state()["rate"]
        rates.setdefault("ytilt", 4.0)
        if t:
            turned = (pitch - t["at"]) * t.get("way", 1.0 if want > t["at"] else -1.0)
            if turned <= -10.0 or (turned < 1.0 and abs(pitch) >= 80.0 and (want - pitch) * pitch < 0.0):
                # (the other way, or still at the stop it is to leave: the stick's sign is wrong. A run
                # took two pushes that read 1.7 and 0.4 the other way for that, and its view stayed on its
                # lower stop for 600 ticks)
                self.look_state()["sign"]["y"] = -self.look_state()["sign"]["y"]
                self.log("t%d the view went the other way or stayed at its stop: the up sign is now %+.0f" % (
                    tick, self.look_state()["sign"]["y"]))
            elif turned >= 3.0 and abs(pitch) < 80.0:
                key = t.get("key", "ytilt")
                rates[key] = min(15.0, max(0.3, 0.5 * rates[key] + 0.5 * turned / t["n"]))
        if abs(pitch - want) <= 15.0 or (t and t["k"] >= 5):
            if t:
                s.pop("tilt")
                self.log("t%d the view tilted from %.0f to %.0f degrees (wanted %.0f) in %d ticks and %d pushes" % (
                    tick, t["from"], pitch, want, tick - t["since"], t["k"]))
            return False
        # (a turn of 40 degrees or more goes four fifths of the way: what a push turns a tick differs by half
        # from one to the next, and a view brought up from the floor went on to 40 to 60 degrees above level)
        turn = abs(want - pitch) * (0.8 if abs(want - pitch) >= 40.0 else 1.0)
        key = "ytilt"
        if turn / rates[key] > 20.0:
            key = "yfull"
            rates.setdefault(key, 3.0 * rates["ytilt"])
        n = max(1, min(40, int(turn / rates[key] + 0.5)))
        way = (0.75 if key == "ytilt" else 1.0) * (1.0 if want > pitch else -1.0) * self.look_state()["sign"]["y"]
        s["tilt"] = {"t0": tick, "n": n, "at": pitch, "way": 1.0 if want > pitch else -1.0, "key": key,
                     "from": t["from"] if t else pitch,
                     "since": t["since"] if t else tick, "k": t["k"] + 1 if t else 1}
        self.send(["+0 stick right 0 %.2f" % way, "+%dt stick right 0 0" % n])
        return True

    def rest(self, fw, tick):
        """In a long stand: the view down at the floor (rest_down), once, 300 ticks after the last hit. (the
        four runs on the ramp before volume 13 made 4.4 game ticks a second with the view level and
        7.8 with it down.)"""
        s = self.s
        if self.o["rest_down"] and tick - s.get("hit_at", -10000) > 300 and (not s.get("rested") or s.get("tilt")):
            s["rested"] = True
            return self.tilt(self.o["rest_down"], fw, tick)
        return False

    def quiet(self, pos, fw, tick):
        """The walk with the view on the floor while no enemy read is within the quiet option's distance (a
        third more to go down) and none has hit for 300 ticks; level again otherwise. True while the view
        turns: the walk waits for it."""
        s = self.s
        if s.get("team") is None or not self.o["quiet"] or not self.o["rest_down"] or self.past(self.o["face"]):
            return not self.risen(fw, tick)
        near = min([math.dist(a[3], pos) for a in s.get("actors") or () if self.enemy(a[2])] or [1e9])
        calm = near > self.o["quiet"] * (1.0 if s.get("rested") else 1.33) and tick - s.get("hit_at", -10000) > 300
        if calm:
            return tick - s.get("rose", -1000) > 100 and self.rest(fw, tick)
        if s.get("rested"):
            s["rose"] = tick
        return not self.risen(fw, tick)

    def risen(self, fw, tick):
        """The view level again after a stand, or when something else left it 45 degrees or more up or down:
        True once it is (or never was)."""
        if self.s.get("rested") or self.s.get("tilt") or abs(self.view(fw)[1]) >= 45.0:
            if self.tilt(0.0, fw, tick):
                return False
            self.s.pop("rested", None)
        return True

    def face(self, target, pos, fw, tick, close=False):
        """Before a push of the walk toward target: from the goal the face option names on, the view is
        turned the way the walk goes when it is face_off degrees or more off it (and level when it is 20 or
        more up or down), three look pushes at most for one push of the walk. True while it turns. (The
        thirteen entries into volume 2 walked in with the view still on the ramp they had come down,
        and the first enemy placed ahead of them came up behind the view.) With close, before a jump, it is turned to
        within 5 degrees, by six look pushes at most: the walk stick's few hundredths to the side that would make up
        for a view 6 to 12 degrees off are too small for the game to read, and a run went 0.5 and 0.9 to
        the side in its first two jumps."""
        s = self.s
        if not self.past(self.o["face"]):
            return False
        if 0 <= tick - s.get("moving_at", -1000) <= 25 and not close:
            return False                    # (the view is on an enemy: Driver.moving)
        if close:
            s["aligning"] = tick
        yaw, pitch = self.view(fw)
        if self.look_judge(tick, yaw, pitch):
            return True
        want = math.degrees(math.atan2(target[1] - pos[1], target[0] - pos[0]))
        err = (want - yaw + 180.0) % 360.0 - 180.0
        axis, e = ("x", err) if abs(err) >= (5.0 if close else self.o["face_off"]) else \
            ("y", -pitch) if abs(pitch) >= 20.0 else (None, 0)
        if axis is None or dxy(target, pos) < 0.5 or s.get("faced", 0) >= (6 if close else 3):
            s["faced"] = 0
            return False
        s["faced"] = s.get("faced", 0) + 1
        line, ticks = self.look_push(axis, e, tick, yaw, pitch) if self.look is None else \
            self.look_both(err, -pitch, tick, yaw, pitch)
        self.send([line, "+%dt stick right 0 0" % ticks])
        return True

    # ---- a vehicle

    def memory(self, address, size):
        """Bytes of the running game, or None."""
        try:
            with open("/proc/%d/mem" % self.pid, "rb", buffering=0) as f:
                f.seek(address & 0xffffffff)
                got = f.read(size)
            return got if len(got) == size else None
        except (OSError, TypeError, ValueError, OverflowError):
            return None

    def vehicles(self, reads, every=False):
        """The level's vehicles of the kinds in RIDES that nobody drives, as (handle, kind, place, how much of its up is
        up, speed a tick, how many sit in it, the way it stands), from the objects' pool; with every, those of any kind,
        driven or not. A placed one stands in no list the watches read. One that the game lets nobody into, a wreck (bit 2
        of its flags at +0x10a, player_interaction_consider_vehicle) or one closed to the player (bit 12 of those at +0x134, vehicle_seat_can_take_unit),
        is left out of them and kept in s["barred"]."""
        pool, types = reads.get(POOL), reads.get(VEHICLE_TYPES)
        heads = self.memory(pool, 12 * POOL_SIZE) if isinstance(pool, int) else None
        if heads is None or not isinstance(types, int):
            self.s["pool_seen"] = 0, 0
            return []
        kinds = {}
        for kind in self.rides(every):
            tag = self.memory(types + kind * 0x28 + 4, 4)
            if tag:
                kinds[struct.unpack("<I", tag)[0]] = kind
        got, barred = [], []
        used = [struct.unpack_from("<HBBII", heads, 12 * i)[1:3] for i in range(POOL_SIZE)]
        self.s["pool_seen"] = sum(f & 1 for f, _ in used), sum(f & 1 and sort == 1 for f, sort in used)
        for i in range(POOL_SIZE):
            salt, flags, sort, _, at = struct.unpack_from("<HBBII", heads, 12 * i)
            if not flags & 1 or sort != 1 or not at:
                continue
            raw = self.memory(at, 0x138)
            if raw is None:
                continue
            tag, child, parent = struct.unpack_from("<I", raw)[0], *struct.unpack_from("<II", raw, 0x10)
            if tag not in kinds or parent & 0xffff != 0xffff:
                continue
            place, ahead, up, speed = (struct.unpack_from("<3f", raw, o) for o in (0x64, 0x70, 0x7c, 0x88))
            seats, n = [], 0
            while child & 0xffff != 0xffff and (child & 0xffff) < POOL_SIZE and n < 16:
                _, _, what, _, there = struct.unpack_from("<HBBII", heads, 12 * (child & 0xffff))
                inner = self.memory(there, 0x200) if there else None
                if inner is None:
                    break
                if what == 0:
                    seats.append(struct.unpack_from("<h", inner, 0x1fc)[0])
                child, n = struct.unpack_from("<I", inner, 0xc)[0], n + 1
            if 0 in seats and not every or any(x != x or abs(x) > 1e5 for x in place):
                continue
            wreck, closed = raw[0x10a] & 4, raw[0x135] & 0x10
            if (wreck or closed) and not every:
                barred.append((salt << 16 | i, kinds[tag], place, "a wreck" if wreck else "closed to the player"))
                continue
            got.append((salt << 16 | i, kinds[tag], place, up[2], math.hypot(*speed), len(seats),
                        math.atan2(ahead[1], ahead[0])))
        if not every:
            self.s["barred"] = barred
        return got

    def platform(self, tick, reads, pos):
        """The fifth level's big moving platform (script object 102, the level's first type of machine), looked up in the
        pool every 60 ticks: {place, ahead, up} in s["platform"], and to the log where it has moved. Its trigger volumes
        84, 85, 86 and 116 hang on it: their boxes are places of its own frame."""
        s = self.s
        p = s.get("platform")
        if p and p["tick"] <= tick < p["tick"] + 60:
            return p
        pool, types, got = reads.get(POOL), reads.get(MACHINE_TYPES), None
        heads = self.memory(pool, 12 * POOL_SIZE) if isinstance(pool, int) and isinstance(types, int) else None
        kind = self.memory(types + 4, 4) if heads else None
        for i in range(POOL_SIZE if kind else 0):
            _, flags, sort, _, at = struct.unpack_from("<HBBII", heads, 12 * i)
            raw = self.memory(at, 0x118) if flags & 1 and sort == 7 and at else None
            if raw and raw[:4] == kind:
                got = [struct.unpack_from("<3f", raw, o) for o in (0x64, 0x70, 0x7c)]
                # (its body, the first of its nodes: a scale, then the ways forward, left and up, and a place;
                # src/trigger_volumes.cpp puts the boxes of its volumes there)
                body = self.memory(at + struct.unpack_from("<h", raw, 0x116)[0], 0x34)
                body = struct.unpack("<13f", body) if body else None
                got.append(None if body is None else (body[1:4], body[4:7], body[7:10], body[10:13]))
                break
        s["platform"] = now = {"tick": tick, "place": got and got[0], "ahead": got and got[1], "up": got and got[2],
                               "body": got and got[3], "said": p and p["said"], "still": tick}
        if got and got[3]:
            at = got[3][3]
            if p and p.get("body") and math.dist(p["body"][3], at) < 0.3:
                now["still"] = p["still"]
            if not now["said"] or math.dist(now["said"], at) > 1.0:
                now["said"] = at
                self.log("t%d the platform's foot at %s, its body at %s, facing %.0f degrees, %.1f from the unit" % (
                    tick, self.where(got[0]), self.where(at), math.degrees(math.atan2(got[3][0][1], got[3][0][0])),
                    math.dist(at, pos)))
        return now

    def on_platform(self, q):
        """A place of the platform's body's own frame in the world, or None while the body is not read."""
        body = (self.s.get("platform") or {}).get("body")
        return None if not body else tuple(body[3][k] + sum(q[i] * body[i][k] for i in range(3)) for k in range(3))

    def others(self, reads, r, at, road):
        """The other vehicles near the one driven, as round_bumps takes them: each with the side the road passes it by.
        (Enemies have theirs on the road or close beside it past volume 51 and in the last tunnel; what is no vehicle, as
        the machine at volume 52, is not seen here and must be planned round.)"""
        got = []
        for v in self.vehicles(reads, True):
            q = self.frame(v[2])
            if v[0] == r["handle"] or dxy(q, at) > 16.0 or abs(q[2] - at[2]) > 4.0:
                continue
            # (no wider: the first way round, 1.0 and 0.75 of it, took a run off one in the last tunnel and into a pillar)
            clear = 1.1 + 0.55 * self.rides(True)[v[1]]
            a, b = min(((road[k - 1], road[k]) for k in range(max(1, r["i"] - 1), min(len(road), r["i"] + 5))),
                       key=lambda ab: off_line(ab[0], ab[1], q)[0])
            if v[4] < 0.05 and off_line(a, b, q)[0] >= clear - 0.2:
                continue                        # (one that stands beside the road: the road is planned past it)
            long = max(1e-6, dxy(a, b))
            left = ((b[0] - a[0]) * (a[1] - q[1]) - (b[1] - a[1]) * (a[0] - q[0])) / long     # (the road, left of it)
            sides = r.setdefault("sides", {})
            if v[0] not in sides or abs(left) > 1.0:
                sides[v[0]] = 1 if left >= 0.0 else -1
            if v[0] not in r.setdefault("met", set()):
                r["met"].add(v[0])
                self.log("t%d another vehicle, kind %d, %.1f away at %s, %.1f off the road" % (
                    r["tick"], v[1], dxy(q, at), self.where(v[2]), abs(left)))
            got.append({"at": q, "side": sides[v[0]], "clear": clear})
        return got

    def unwanted(self, tick, reads, pos):
        """A seat the driver has no use for: any but the fourth level's vehicles' drivers'. Out of it again by the action
        button, and no weapon looked for there any more. True while it sits in one. (A run held the button
        for a fallen enemy's weapon beside a mounted gun in the third level, sat down at the gun, and stayed there.)"""
        s, seat = self.s, self.s.get("seat")
        if s.get("seventh") and self.goals[s["goal"]] in ("scene7", "fly7", "land7"):
            return False                    # (a scene puts it in that one)
        if s.get("later") and seat and seat["seat"] and self.later_boarding():
            return False                    # (it is meant to be on that one; a gun's own seat is no such place)
        u = s.get("unseat")
        if not seat:
            if u:
                s.pop("unseat")
                self.reset_walk()
                self.log("t%d out of the seat at %s after %d ticks" % (tick, self.where(pos), tick - u["t0"]))
            return False
        if not u or u["t0"] > tick or u["handle"] != seat["handle"]:
            kind = None
            if s.get("fourth") and seat["seat"] == 0 and not s.get("ride") and self.by_road(pos):
                kind = next((v[1] for v in self.vehicles(reads, True) if v[0] == seat["handle"]), None)
            if s.get("ride") and seat["seat"] == 0 or kind in self.rides():
                return False
            for k in ("board", "take", "pending", "retreat", "rush", "return", "hunted"):
                s.pop(k, None)
            self.fight_end(tick, "in a seat")
            u = s["unseat"] = {"t0": tick, "handle": seat["handle"], "asked": -1000, "tries": 0}
            s.setdefault("seat_bad", []).append(tuple(seat["place"]))
            self.log("t%d in seat %d of something at %s that is not to be driven: out of it" % (
                tick, seat["seat"], self.where(seat["place"])))
        if tick - u["asked"] >= 75:
            u["asked"], u["tries"] = tick, u["tries"] + 1
            self.send(["+0 drop", "+0 stick left 0 0", "+0 stick right 0 0", "+0 up right-trigger", "+0 press x-button 35t"])
            s["trigger"] = False
        return True

    def standing_by(self, reads, pos, own=None, within=4.5):
        """What stands round a place, for the log: the objects of the pool that no other one carries, nearest first, by
        sort (0 a unit, 1 a vehicle, 6 scenery, 7 a machine, 11 a crate) and place."""
        pool, got = reads.get(POOL), []
        heads = self.memory(pool, 12 * POOL_SIZE) if isinstance(pool, int) else None
        for i in range(POOL_SIZE if heads else 0):
            salt, flags, sort, _, at = struct.unpack_from("<HBBII", heads, 12 * i)
            raw = self.memory(at, 0x100) if flags & 1 and at and sort in (0, 1, 6, 7, 11) and salt << 16 | i != own else None
            if raw is None or struct.unpack_from("<I", raw, 0x14)[0] & 0xffff != 0xffff:
                continue
            place = struct.unpack_from("<3f", raw, 0x64)
            if all(x == x for x in place) and dxy(place, pos) <= within and abs(place[2] - pos[2]) <= 4.0:
                got.append((dxy(place, pos), sort, self.where(place)))
        return "; ".join("sort %d %s" % g[1:] for g in sorted(got)[:12]) or "nothing"

    def seated(self, reads):
        """What the unit sits in, as {handle, seat, place, forward, up, speed}, or None on foot."""
        handle, seat = reads.get(RIDE), reads.get(RIDE_SEAT)
        if not isinstance(handle, int) or not isinstance(seat, int) or \
                handle & 0xffff == 0xffff or seat & 0xffff == 0xffff:
            return None
        got = [f3(reads.get(w)) for w in RIDE_READS[2:]]
        if any(v is None or any(x != x or abs(x) > 1e5 for x in v) for v in got):
            return None
        return dict(zip(("place", "forward", "up", "speed"), got), handle=handle & 0xffffffff, seat=seat & 0xffff)

    def rides(self, every=False):
        """The kinds of vehicle the unit drives in this level, by the level's own numbers; with every, each kind's radius."""
        fifth = self.s.get("fifth")
        if self.s.get("seventh"):
            return {}
        if self.s.get("sixth"):
            return RIDE_SIZE6 if every else RIDES6
        return (RIDE_SIZE5 if fifth else RIDE_SIZE) if every else RIDES5 if fifth else RIDES

    def by_road(self, pos):
        """Whether there is a road for a vehicle where the unit is: in the fourth level always, in the fifth as far as RIDE_TO5."""
        if self.s.get("sixth"):
            return self.goals[self.s.get("goal", 0)] == "board6" and (not self.peeked() or bool(self.s["globals"].get(27)))
        return not self.s.get("fifth") or self.s.get("goal", 0) <= GOALS5.index(2073) and self.frame(pos)[0] < RIDE_TO5

    def board(self, tick, reads, pos, fw):
        """On foot, from RIDE_FROM on: to the nearest vehicle that nobody drives, within ride_near, and into it by the
        action button, from its sides in turn. True while it does."""
        s = self.s
        if not self.o["ride"] or not s.get("fourth") or s.get("later") or not self.by_road(pos):
            s.pop("board", None)
            return False
        if not 0 <= tick - s.get("free_look", -1000) < 600 and not s.get("board"):
            # (all of them told to the log, once in 600 ticks when there is something new)
            s["free_look"] = tick
            free = self.vehicles(reads)
            barred = s.get("barred") or []
            if (sorted(v[0] for v in free), sorted(v[0] for v in barred)) != s.get("board_free"):
                s["board_free"] = sorted(v[0] for v in free), sorted(v[0] for v in barred)
                self.log("t%d %d objects in use, %d of them vehicles; that nobody drives: %s%s" % (
                    tick, s["pool_seen"][0], s["pool_seen"][1], "; ".join("kind %d at %s" % (
                        v[1], self.where(v[2])) for v in free[:8]) or "none",
                    "; not to be entered: " + "; ".join("kind %d at %s, %s" % (v[1], self.where(v[2]), v[3])
                                                        for v in barred[:8]) if barred else ""))
        if not s.get("fifth") and not s.get("sixth") and (s["goal"] < GOALS4.index(RIDE_FROM) or
                                   self.goals[s["goal"]] == 1065 and self.frame(pos)[1] > LAST_GAP - 1.0):
            s.pop("board", None)
            return False
        b = s.get("board")
        if b and (b["t0"] > tick or b["handle"] in s.get("refused", ())):
            b = s.pop("board") and None
        if not b:
            if 0 <= tick - s.get("board_look", -1000) < 30:
                return False
            s["board_look"] = tick
            if s.get("fifth") and tick < s.get("board_tick", tick + 1):
                s.pop("board_bad", None)            # (the level's ticks begin again after its opening, with the vehicle in place)
            s["board_tick"] = tick
            bad = s["board_bad"] = {k: at for k, at in s.get("board_bad", {}).items() if tick - 6000 <= at <= tick}
            near = [v for v in self.vehicles(reads) if v[0] not in bad and v[0] not in s.get("refused", ()) and
                    dxy(v[2], pos) <= (2.2 if s.get("fetching") and s.get("return") else self.o["ride_near"]) and
                    abs(v[2][2] - pos[2]) <= 1.8 and (not s.get("sixth") or abs(v[2][1]) > 1.6) and
                    (v[3] > 0.5 or v[0] in s.get("ridden", ()) and dxy(v[2], pos) <= 3.0)]
            for v in near:
                if v[0] not in s.setdefault("vehicles_seen", set()):
                    s["vehicles_seen"].add(v[0])
                    self.log("t%d a vehicle of kind %d that nobody drives at %s, %.1f away, %d sitting in it" % (
                        tick, v[1], self.where(v[2]), dxy(v[2], pos), v[5]))
            # (a moving one is let come to a stop first, and the one it was just thrown from before any other: a run went
            # for one 6.4 away with its own rolling 0.4 beside it, and lost its life there)
            own = [v for v in near if v[0] in s.get("ridden", ()) and dxy(v[2], pos) <= 3.0]
            if own and min(v[4] for v in own) >= 0.05:
                s["board_look"] = tick - 24
                return False
            near = [v for v in own or near if v[4] < 0.05]
            if not near:
                return False
            v = min(near, key=lambda v: dxy(v[2], pos))
            b = s["board"] = {"t0": tick, "handle": v[0], "kind": v[1], "walks": 0, "tries": 0, "held": None,
                              "best": dxy(v[2], pos)}
            self.send(["+0 drop", "+0 stick left 0 0", "+0 stick right 0 0"])
            s["trigger"] = False
            s.pop("pending", None)
            self.reset_walk()
            self.log("t%d to the vehicle at %s, %.1f away" % (tick, self.where(v[2]), dxy(v[2], pos)))
        now = [v for v in self.vehicles(reads) if v[0] == b["handle"]]
        if not now or tick - b["t0"] > 900 or b["tries"] >= 6 or b["walks"] >= 25 or dxy(now[0][2], pos) > 30.0:
            self.log("t%d not into the vehicle (%s) after %d walks and %d tries, at %s" % (
                tick, "gone or taken" if not now else "%.2f away" % dxy(now[0][2], pos), b["walks"], b["tries"],
                self.where(pos)))
            # (one that could not be walked to is tried again in 300 ticks, from further on: a run pushed at
            # the wall between it and the one beside volume 53's ramp, and had left that alone when it came round)
            # (nor does one count that the game itself took away, as the fifth level's opening does with the one at its start)
            s.setdefault("board_bad", {})[b["handle"]] = tick if b["tries"] else \
                tick - (5990 if now and dxy(now[0][2], pos) > 30.0 else 5700)
            if b["tries"] >= 6:
                s.setdefault("refused", set()).add(b["handle"])
            s.pop("board")
            self.reset_walk()
            return False
        pend = s.get("pending")
        if pend and tick < pend["t0"] + pend["n"] + 4:
            return True
        s.pop("pending", None)
        if b["held"] is not None and tick < b["held"] + 45:
            return True
        at, head = now[0][2], now[0][6]
        reach, (ahead, left), sides = self.rides()[b["kind"]]
        mark = (at[0] + ahead * math.cos(head) - left * math.sin(head), at[1] + ahead * math.sin(head) + left * math.cos(head))
        # (one that lies on its side, its own just now: the same button beside it turns it back up, whatever the side or the
        # view, player_interaction_consider_vehicle's second half; a run walked 40 on from one)
        over = now[0][3] <= 0.5
        if b.get("turned") and now[0][4] >= 0.05:
            return True
        if over:
            sides, mark, reach = (math.degrees(math.atan2(pos[1] - at[1], pos[0] - at[0]) - head),), at, 0.9
            b.pop("sides", None)
        elif b.get("turned"):
            b.pop("sides", None)
            b["turned"] = False
        # (each try from another side of the seat's marker, of those the game takes the unit from, the nearest first)
        def beside(side):
            way = head + math.radians(side)
            return mark[0] + reach * math.cos(way), mark[1] + reach * math.sin(way)
        order = b.setdefault("sides", sorted(sides, key=lambda side: dxy(beside(side), pos)))
        spot = beside(order[b["tries"] % len(order)])
        d = dxy(pos, spot)
        if d > 1.5:
            # (four walks that brought it no nearer: something stands between. A run pushed 25 times at the crate that had
            # held the vehicle, 900 ticks each time)
            b["stuck"] = 0 if d < b.get("near", 1e9) - 0.4 else b.get("stuck", 0) + 1
            b["near"] = min(d, b.get("near", 1e9))
            if b["stuck"] >= 4:
                b["walks"] = 25
                return True
        if d > 0.25 and (b["held"] is None or b["walked"] < 3):
            b["walks"], b["walked"] = b["walks"] + 1, b.get("walked", 0) + 1
            self.push(pos, fw, spot, max(4, min(30, int(d / SPEED) + 2)), tick, "away")
            return True
        yaw, pitch = self.view(fw)
        if self.look_judge(tick, yaw, pitch):
            return True
        want = math.degrees(math.atan2(mark[1] - pos[1], mark[0] - pos[0]))
        err = (want - yaw + 180.0) % 360.0 - 180.0
        if (abs(err) > 20.0 or abs(pitch + 15.0) > 25.0) and b.get("faced", 0) < 4:
            b["faced"] = b.get("faced", 0) + 1
            line, ticks = self.look_both(err, -15.0 - pitch, tick, yaw, pitch) if self.look is not None else \
                self.look_push("x", err, tick, yaw, pitch)
            self.send([line, "+%dt stick right 0 0" % ticks])
            return True
        self.send(["+0 press x-button 35t"])
        b.update(held=tick, tries=b["tries"] + 1, walked=0, faced=0)
        if over:
            b["turned"] = True
            self.log("t%d the vehicle lies on its side, its up at %.2f: the action button beside it, %.2f from its middle, to turn "
                     "it back up (try %d)" % (tick, now[0][3], dxy(pos, at), b["tries"]))
            return True
        self.log("t%d the action button at the vehicle, %.2f from its middle and %.2f from the seat, %+.0f degrees off its "
                 "way, the view %+.0f degrees off the seat (try %d)" % (tick, dxy(pos, at), dxy(pos, mark), (math.degrees(
                     math.atan2(pos[1] - mark[1], pos[0] - mark[0]) - head) + 180.0) % 360.0 - 180.0, err, b["tries"]))
        return True

    def fetch(self, tick, reads, pos):
        """On foot on the road with nobody near: back along it to a vehicle that nobody drives, RIDE_BACK of road at most
        and one that has carried the unit before others; each once in 6,000 ticks. True when a walk to one begins.
        (A run lost its life to one shot on foot between volumes 51 and 52, twice; from a seat it had crossed
        that ground in 160 ticks unhurt.)"""
        s, road = self.s, ROAD4
        if not self.o["ride"] or not s.get("fourth") or s.get("fifth") or s.get("sixth") or s["goal"] < GOALS4.index(RIDE_FROM) or \
                self.goals[s["goal"]] == 1065 or 0 <= tick - s.get("fetch_look", -1000) < 60 or not self.calm(tick):
            return False
        s["fetch_look"], at = tick, self.frame(pos)

        def on_road(q, most):
            k = min(range(len(road)), key=lambda k: dxy(road[k], q) + 4.0 * abs(road[k][2] - q[2]))
            off = min(off_line(road[j - 1], road[j], q)[0] for j in range(max(1, k), min(len(road), k + 2)))
            return k if off <= most and abs(road[k][2] - q[2]) <= 2.0 else None
        here = on_road(at, 6.0)
        if here is None:
            return False
        went, ridden, bad = s.setdefault("fetched", {}), s.get("ridden", ()), s.get("board_bad", {})
        found = []
        s.pop("fetching", None)
        for v in self.vehicles(reads):
            there = on_road(self.frame(v[2]), 4.0)
            if there is None or there > here or dxy(v[2], pos) <= 2.2 or v[3] <= 0.5 or v[4] >= 0.05 or v[0] in s.get("refused", ()) or \
                    tick - 6000 <= went.get(v[0], -10000) <= tick or v[0] in bad and v[0] not in ridden:
                continue
            long = sum(dxy(road[k - 1], road[k]) for k in range(there + 1, here + 1))
            if long <= RIDE_BACK:
                found.append((v[0] not in ridden, long, there, v))
        if not found:
            return False
        _, long, there, v = min(found, key=lambda f: f[:3])
        went[v[0]] = tick
        bad.pop(v[0], None)
        # (by the road's places to the one nearest it, and only from there straight to it: a crate stood on the line there)
        q = self.frame(v[2])
        a, b = min(((road[k - 1], road[k]) for k in range(max(1, there), min(len(road), there + 2))),
                   key=lambda ab: off_line(ab[0], ab[1], q)[0])
        k = max(0.0, min(1.0, off_line(a, b, q)[1]))
        last = tuple(m + k * (n - m) for m, n in zip(a, b))
        s["return"] = [self.unframe(q) + (q[2] + s["origin"][2],) for q in road[there:here + 1][::-1] + (last,)]
        s["return_from"], s["fetching"] = tick + 900, v[0]              # (1,800 ticks in all for a walk of this length)
        self.log("t%d back along the road for the vehicle of kind %d at %s, %.0f of road" % (tick, v[1], self.where(v[2]), long))
        return True

    @staticmethod
    def bump(r, at, head, road):
        """What holds the vehicle, 1.0 before its middle, kept with the side to pass it by: the road's, and the other
        one from the third time there on, turn about. (A run came off the bend before volume 48 1.8 wide,
        rode up on a crate as high as a knee, and drove back at it from each way back it took.)"""
        h = math.radians(head)
        q = (at[0] + math.cos(h), at[1] + math.sin(h))
        old = [b for b in r.setdefault("bumps", []) if math.dist(b["at"], q) < 2.0]
        if old:
            old[0]["n"] += 1
            if old[0]["n"] % 2:
                old[0]["side"] = -old[0]["side"]
            return
        a, b = min(((road[k - 1], road[k]) for k in range(max(1, r["i"] - 1), min(len(road), r["i"] + 2))),
                   key=lambda ab: off_line(ab[0], ab[1], q)[0])
        k = max(0.0, min(1.0, off_line(a, b, q)[1]))
        to = (a[0] + k * (b[0] - a[0]) - q[0], a[1] + k * (b[1] - a[1]) - q[1])
        r["bumps"].append({"at": q, "n": 1, "side": 1 if to[1] * math.cos(h) - to[0] * math.sin(h) >= 0.0 else -1})

    def tips(self, r, tick, up, stick, speed):
        """Whether the ridden vehicle is tipping over, so that the stick is let go: its upward axis (its height, 1 when it
        stands) under TIP and falling, or under TIP_LOST; TIP_LONG ticks at most, and not again before it was up at 0.8.
        One that something held, and that rode up on it, then goes the other way for 30 ticks, not at it again."""
        was, r["up"] = r.get("up"), (tick, up)
        if up < 0.9:
            self.s["tilt_at"] = tick                # (sample_rate: from here to nothing it takes 10 to 20 ticks)
        if up >= 0.8:
            r.pop("tip", None)
            return False
        fall = (was[1] - up) / (tick - was[0]) if was and was[0] < tick else 0.0
        tip = r.get("tip")
        if tip and tip.get("over") and up < TIP_LOST and fall > 0.004:
            tip = None                              # (held again before it stood, and falling again)
        if tip is None:
            if not (up < TIP and (fall > 0.004 or up < TIP_LOST) or up - 6.0 * fall < TIP_LOST):
                return False
            tip = r["tip"] = {"t0": tick, "stick": stick[1], "slow": speed < 1.5, "low": up}
            r["tips"] = r.get("tips", 0) + 1
            self.log("t%d the vehicle tips: its up at %.2f, %.3f less a tick, speed %.1f: the stick let go (%d)" % (
                tick, up, fall, speed, r["tips"]))
        tip["low"] = min(tip["low"], up)
        if tick - tip["t0"] >= TIP_LONG or up >= TIP_LOST + 0.05 and fall < -0.004:
            if not tip.get("over"):
                tip["over"] = True
                if tip["slow"]:
                    r["back"] = tick + 30 if tip["stick"] > 0.0 else -1
                self.log("t%d the vehicle's up at %.2f again, %.2f the least, after %d ticks: the stick %s" % (
                    tick, up, tip["low"], tick - tip["t0"], "back" if r.get("back", -1) > tick else "ahead"))
        return not tip.get("over")

    def ride(self, seconds, tick, reads, pos):
        """In the driver's seat: along ROAD4 (or ROAD5) by the view (the vehicle turns the way the view does) with the move stick
        ahead, its gun fired at an enemy before it; back and round where it stands; out of it at the road's end, or once
        it is held too long. True while it drives."""
        s, seat = self.s, s_seat(self.s)
        if seat is None:
            r = s.pop("ride", None)
            if r:
                self.send(["+0 drop", "+0 stick left 0 0", "+0 stick right 0 0", "+0 up right-trigger"])
                s["trigger"] = False
                self.reset_walk()
                for k in ("trail", "trail_full", "retreat", "restored", "return", "take"):
                    s.pop(k, None)
                self.log("%.1f s t%d: out of the vehicle at %s after %d ticks and %.0f of road" % (
                    seconds, tick, self.where(pos), tick - r["t0"], r["went"]))
                # (thrown out in the last tunnel with 0.19 of the shield and 205 rounds, a run went back 1.9,
                # in the sight of two, and fought there until it was dead 800 ticks later)
                if self.goals[s["goal"]] == 1065 and self.frame(pos)[1] > LAST_RUN:
                    self.run_for(seconds, tick, pos, "on foot before the last volume", 900)
            return False
        r = s.get("ride")
        # (a set back into the seat begins it anew too: a run, 600 ticks back and still at the road's place of
        # before, steered 26 off the road, at a wall)
        if r is None or r["tick"] > tick or r["handle"] != seat["handle"]:
            s.pop("board", None)
            for k in ("pending", "retreat", "take", "rush", "return", "hunted"):
                s.pop(k, None)
            self.fight_end(tick, "in a vehicle")
            self.reset_walk()
            r = s["ride"] = {"t0": tick, "handle": seat["handle"], "i": None, "went": 0.0, "last": pos, "slow": 0,
                             "gain": 1.0, "held": 0, "tick": tick, "bumps": r["bumps"] if r and r.get("bumps") else []}
            s.setdefault("ridden", set()).add(seat["handle"])
            self.log("%.1f s t%d: in the vehicle, seat %d, at %s" % (seconds, tick, seat["seat"], self.where(pos)))
        self.ride_goals(seconds, tick, reads, pos)
        other = getattr(self, "other", None)
        if other is not None and not r["went"] and other.comes(seat["handle"], pos) and 0 <= tick - r["t0"] < 1500:
            r["tick"], r["last"] = tick, pos
            return True                 # (nothing is pushed until the second one sits in it too, or has given it up)
        ticks, moved = tick - r["tick"], dxy(pos, r["last"])
        if not ticks:
            return True                 # (the game stands: nothing is sent, the last lines let go by themselves)
        r["went"], r["last"], r["tick"] = r["went"] + moved, pos, tick
        pace = self.running_pace()
        yaw, pitch = s.get("view") or self.view(s["fw_seen"])
        at = self.frame(pos)
        road = ROAD5 if s.get("fifth") else ROAD4
        if r["i"] is None:
            r["i"] = max(1, min(range(len(road)), key=lambda k: dxy(road[k], at) + 4.0 * abs(road[k][2] - at[2])))
        # the place on the road, and one ahead of it by some ticks of the vehicle's own way
        best = min(((off_line(road[k - 1], road[k], at), k) for k in range(max(1, r["i"] - 1), min(len(road), r["i"] + 4))),
                   key=lambda x: x[0][0] + max(0.0, abs(x[0][2] - at[2]) - 1.5))
        (off, t, _), r["i"] = best
        gone = sum(dxy(road[k - 1], road[k]) for k in range(1, r["i"])) + min(1.0, t) * dxy(road[r["i"] - 1], road[r["i"]])
        if r["i"] >= len(road) - 1 and t >= 1.0:
            if tick - r.get("left", -1000) > 60:
                r["left"] = tick
                self.log("t%d the road's end at %s" % (tick, self.where(pos)))
                self.send(["+0 drop", "+0 stick left 0 0", "+0 stick right 0 0", "+0 up right-trigger", "+0 press x-button 35t"])
                s["trigger"] = False
            return True
        speed = math.hypot(seat["speed"][0], seat["speed"][1])
        ahead = max(3.5, min(9.0, 3.0 + 10.0 * speed))
        if tick - r.get("looked", -1000) >= 10:
            r["looked"], r["others"] = tick, self.others(reads, r, at, road)
        aim = round_bumps(at, along(road, r["i"], t, ahead), r.setdefault("bumps", []) + r["others"])
        want = math.degrees(math.atan2(aim[1] - at[1], aim[0] - at[0])) + math.degrees(s["fa"])
        head = math.degrees(math.atan2(seat["forward"][1], seat["forward"][0]))
        err = (want - yaw + 180.0) % 360.0 - 180.0
        turn = (want - head + 180.0) % 360.0 - 180.0
        # what the last push turned the view, against what it was to: a seat has a look speed of its own
        last = r.get("push")
        if last and abs(last[1]) > 6.0:
            did = (yaw - last[0] + 180.0) % 360.0 - 180.0
            if did * last[1] > 0.0:
                r["gain"] = min(3.0, max(0.4, 0.8 * r["gain"] + 0.2 * r["gain"] * last[1] / did))
        stick = (0.0, 1.0 if abs(turn) < 50.0 else 0.6 if abs(turn) < 100.0 else 0.0)
        # (one that rolls on wheels does not turn while it stands: a run, back in its seat with the vehicle's nose
        # 164 degrees off the road, let go of the stick to turn on the spot and stood there for its last 520 ticks)
        r["idle"] = 0 if stick[1] else 45 if r.get("idle", 0) >= 45 else r.get("idle", 0) + ticks if moved < 0.02 * ticks else 0
        if r["idle"] >= 45:
            stick = (0.0, 0.6)
        if r.get("back", -1) > tick:
            stick = (0.0, -1.0)
        else:
            r["slow"] = r["slow"] + ticks if moved < 0.02 * ticks and stick[1] else 0
            if r["slow"] >= 45:
                r["slow"], r["held"] = 0, r["held"] + 1
                r["held_at"] = max(r.get("held_at", 0.0), gone)
                r["back"] = tick + 30 + 10 * (r["held"] % 4)
                self.bump(r, at, head - math.degrees(s["fa"]), road)
                stick = (0.0, -1.0)
                self.log("t%d the vehicle stands at %s, %.1f off the road, %+.0f degrees to turn: back (%d); round it: %s" % (
                    tick, self.where(pos), off, turn, r["held"], self.standing_by(reads, pos, r["handle"])))
            elif r["held"] and gone > r["held_at"] + 10.0:
                r["held"] = 0               # (well past it on the road)
        if stick[1] > SLOW_STICK and any(math.hypot(at[0] - x, at[1] - y) <= far for x, y, far in SLOW4):
            stick, s["tilt_at"] = (0.0, SLOW_STICK), tick
        if self.tips(r, tick, seat["up"][2], stick, speed):
            stick, r["slow"] = (0.0, 0.0), 0
        # (before the gap at the last tunnel's end: no vehicle comes through it, and one left in it is in the way)
        gap = self.goals[s["goal"]] == 1065 and at[1] > LAST_GAP
        if gap and 0 <= tick - r.get("gap_at", -1000) < 75:
            return True                     # (it is getting out)
        if gap and moved > 0.05 * ticks and at[1] < LAST_GAP + 6.0:
            gap, stick = False, (0.0, -1.0)     # (first to a stand: left at its speed it would roll into the gap)
        if gap or r["held"] >= 7 or seat["up"][2] < 0.2:
            r["over"] = r.get("over", 0) + ticks
            if gap or r["over"] >= 60 or r["held"] >= 7:
                self.log("t%d out of the vehicle at %s: %s" % (tick, self.where(pos), "the rest is walked" if gap else
                                                               "held too long" if r["held"] >= 7 else "on its side"))
                if gap or r["held"] >= 7:           # (one on its side is turned back up, and boarded again)
                    s.setdefault("board_bad", {})[r["handle"]] = tick
                self.send(["+0 drop", "+0 stick left 0 0", "+0 stick right 0 0", "+0 up right-trigger", "+0 press x-button 35t"])
                s["trigger"], r["held"], r["over"] = False, 0, 0
                r["gap_at"] = tick if gap else r.get("gap_at", -1000)
                return True
        else:
            r["over"] = 0
        lines = [(0, "stick left %.3f %.3f" % stick), (50, "stick left 0 0")]
        # (an enemy before it: up or down to it too, and the gun)
        foe = [a for a in s.get("actors") or () if self.enemy(a[2]) and math.dist(a[3], pos) <= 25.0]
        foe = min(foe, key=lambda a: math.dist(a[3], pos)) if foe else None
        up, fire = -4.0 - pitch, False
        if foe:
            way = math.degrees(math.atan2(foe[3][1] - pos[1], foe[3][0] - pos[0]))
            aside = (way - yaw + 180.0) % 360.0 - 180.0
            flat = max(0.5, dxy(foe[3], pos))
            if abs(aside) <= 25.0:
                up = math.degrees(math.atan2(foe[3][2] - pos[2] - 0.2, flat)) - pitch
            fire = abs(aside) <= max(6.0, math.degrees(math.atan2(0.8, flat))) and flat <= 22.0
        ex, ey = (max(-60.0, min(60.0, e)) * r["gain"] for e in (err, up))
        r["push"] = (yaw, err if abs(err) <= 60.0 else math.copysign(60.0, err))
        if self.look is not None and max(abs(ex), abs(ey)) >= 1.5:
            v, long = self.look.push(ex if abs(ex) >= 1.0 else 0.0, ey if abs(ey) >= 3.0 else 0.0,
                                     max(4, ticks) / pace, self.look_held)
            x, y = self.look.stick(-v[0], v[1])
            lines += [(0, "stick right %.3f %.3f" % (x, y)), (long * pace, "stick right 0 0")]
        else:
            lines.append((0, "stick right 0 0"))
        if s.get("fifth"):                  # (its gun fires once a pull, some two seconds apart)
            if s.get("trigger"):
                s["trigger"] = False
                lines.append((0, "up right-trigger"))
            elif fire and flat >= 3.5 and not 0 <= tick - r.get("shot", -1000) < 40:
                r["shot"], s["trigger"] = tick, True
                lines.append((0, "down right-trigger"))
        elif fire != bool(s.get("trigger")):
            s["trigger"] = fire
            lines.append((0, "down right-trigger" if fire else "up right-trigger"))
        self.send_timed(lines, pace, {})
        if tick - r.get("said", -1000) >= 100:
            r["said"] = tick
            self.log("t%d driving at %s: %.2f a tick, %.1f off the road, the view %+.0f and the vehicle %+.0f degrees off, "
                     "gain %.2f, point %d of %d%s" % (tick, self.where(pos), moved / ticks, off, err, turn, r["gain"], r["i"],
                                                     len(road), ", firing" if fire else ""))
        return True

    def ride_goals(self, seconds, tick, reads, pos):
        """Every goal up to the last one whose volume the vehicle is in counts as passed: some are a short walk's from
        the road, and no script needs them."""
        s = self.s
        for k in range(min(len(self.goals), s["goal"] + 12) - 1, s["goal"] - 1, -1):
            goal = self.goals[k]
            b = box(reads, goal % FOURTH) if isinstance(goal, int) else None
            if b is not None and inside(pos, b):
                while s["goal"] <= k:
                    self.passed(seconds, tick, pos, "driven into volume %d" % goal if s["goal"] == k else "driven past")
                return

    # ---- the fight: the view turned at the nearest enemy, the trigger held

    def enemy(self, team):
        # (in the sixth level the unit is of the other side: its friends there are of team 3. A run beat nine of
        # the fifteen that stand with it at the start before this was seen)
        if self.s.get("later"):
            return self.s.get("team") is not None and team != self.s["team"] and team not in later.LEVELS[self.s["later"]]["friends"]
        friends = FRIENDS7 if self.s.get("seventh") else FRIENDS6 if self.s.get("sixth") else \
            [int(x) for x in self.o["friends"].split(",") if x]
        return self.s.get("team") is not None and team != self.s["team"] and team not in friends

    def wanted(self, foes):
        """Of these actors those of the squads the goal waits for (ONLY), while there are any; else all."""
        squads = ONLY.get(self.goals[self.s["goal"]], ()) if "goal" in self.s else ()
        return [a for a in foes if a[1] in squads] or foes

    @staticmethod
    def sees(a):
        """Whether the actor's sight of the unit is read and more than nothing (0: not seen, -1: it knows nothing of
        the unit)."""
        return len(a) > 4 and (a[4] or 0) > 0

    def hidden(self, a, d, tick):
        """Whether the enemy a, d away, is one the fight passes over: it has not seen the unit for the unseen
        option's ticks (sight, read from what the actor knows of the unit: a wall is in between, or it has not
        noticed the unit, or knows nothing of it), and is not within step_away. One whose sight is not read
        never is. (Runs fired hundreds of bursts at enemies behind walls: the driver knew where
        one stands and no more.)"""
        blind = self.s.setdefault("blind", {})
        if len(a) < 5 or a[4] is None or a[4] > 0:
            blind.pop(a[0], None)
            return False
        since = blind.setdefault(a[0], tick)
        if since > tick:                    # (of a later game time, the level set back since)
            since = blind[a[0]] = tick
        # (one near too, once it has not seen the unit for 150 ticks and nothing has hit it in as many: a run
        # stepped back from one 1.6 away behind a wall and walked up again for 1,200 ticks)
        still = tick - since >= max(150, self.o["unseen"]) and tick - self.s.get("hit_at", -10000) > 150
        return bool(self.o["unseen"]) and tick - since >= self.o["unseen"] and (d > self.o["step_away"] or still)

    def fallen(self, f, tick):
        """The fight's target gone from the actors read: where it stood last, for its weapon."""
        if f.get("place") and f.get("target") is not None and \
                not any(a[0] == f["target"] for a in self.s.get("actors") or ()):
            self.s["fallen"] = [x for x in self.s.get("fallen", []) if x[1] <= tick][-7:] + [(f["place"], tick)]
            f["place"] = None

    def dry(self):
        """Whether both weapons are read without a round. One taken from an enemy may read none and still fire
        (an energy weapon has no magazine), so that one is not dry for 10 full bursts, counted again from each that
        does harm (the first one taken did none in 21)."""
        s = self.s
        now, other = s.get("rounds") or (None, None)
        if s.get("fresh") is not None and s["fresh"] == s.get("weapon") and s.get("fresh_bursts", 0) < 10:
            return False
        return now == 0 and not other

    def arms(self, tick, pos, only_ask=False):
        """The way, in the world's places, to the nearest of the goal's known weapons whose box the unit is in, or None.
        Each is gone to once in 3,000 ticks (a row has four racks), and again after the level is set back."""
        s = self.s
        known = ARMS.get(self.goals[s["goal"]], ()) if "goal" in s and "origin" in s else ()
        went = s["arms"] = {k: at for k, at in s.get("arms", {}).items() if tick - 3000 <= at <= tick}
        at = self.frame(pos) if known else None
        left = [way for way, (x0, x1, y0, y1) in known if way[-1] not in went and
                abs(min(way, key=lambda q: dxy(q, at))[2] - at[2]) <= 0.5 and
                x0 <= at[0] <= x1 and y0 <= at[1] <= y1]
        if not left:
            return None
        def walk(w):        # (the walk's length and not the straight line: a wall is between the two rows)
            k = min(range(len(w)), key=lambda i: dxy(w[i], at))
            return dxy(w[k], at) + sum(dxy(a, b) for a, b in zip(w[k:], w[k + 1:]))
        way = min(left, key=walk)
        have = sum(n or 0 for n in s.get("rounds") or ())
        if self.goals[s["goal"]] in (17, 41, 40) and walk(way) > (3.5 if have > 120 else 9.0 if have > 60 else 99.0):
            return None         # (back through a room or two only with next to nothing left: a hand holds 240)
        if only_ask:
            return way
        went[way[-1]], s["arms_last"] = tick, way[-1]
        # (the whole line back, as far as the first of its places that is on the goal's own way: a run had come to one
        # rack from another, and its way back ended there, with the room's wall before the next place)
        goal, back = self.goals[s["goal"]], []
        ways = [HINTS.get(goal, ())] + [lead for lead, j in LEADS.get(goal, ())]
        for q in way[-2::-1]:
            back.append(self.unframe(q) + (q[2] + s["origin"][2],))
            if any(dxy(q, w) < 1.0 and len(w) > 2 and abs(w[2] - q[2]) < 0.6 for l in ways for w in l):
                break
        s["arms_back"] = back
        k = min(range(len(way)), key=lambda i: dxy(way[i], at))
        return [self.unframe(q) + (q[2] + s["origin"][2],) for q in way[k:]]

    def calm(self, tick):
        """The shield up (0.9) and no hit for 150 ticks."""
        return (self.s.get("vit_now") or (0, 0, 1.0, 1.0))[3] >= 0.9 and tick - self.s.get("hit_at", -10000) > 150

    def short(self):
        """Whether both weapons together have no more rounds than the goal asks a trip to the level's own weapons for."""
        s = self.s
        now, other = s.get("rounds") or (None, None)
        under = ARMS_UNDER.get(self.goals[s["goal"]], 0) if "goal" in s else 0
        # (in the sixth level that number alone: with 98 and 100 of two charges a run went for the same weapon six times)
        return now is not None and now + (other or 0) <= (
            under if self.goals in (GOALS6, GOALS7) and under else max(self.o["arms_under"], under))

    def take(self, tick, pos, fw):
        """With both weapons dry and no enemy near (a run went into volume 2 with 99 rounds in the second
        and had none left on volume 17's floor, where its bursts did nothing), or only the second,
        the first low and the shield up: to where an enemy fell, within 7 on this floor, and the action button held
        30 ticks there for its weapon, three tries a little apart. True while it does."""
        s = self.s
        t = s.get("take")
        if t and (t["t0"] > tick or tick - t["t0"] > (900 if t.get("via") is not None else 500)):
            if t.get("via") is not None and not t["tries"] and t["held"] is None:
                # (never come to, a fight between: it may be gone to again. A run walked on with none)
                s.get("arms", {}).pop(s.get("arms_last"), None)
            t = s.pop("take") and None
        if t:
            # (the way is taken up anew after it, at the place then nearest: a run came away from the second
            # row of racks with 220 rounds and pushed at its way's place of before through a wall for 700 ticks)
            for k in ("hint_i", "hint_line", "hint_off", "hint_fail"):
                s.pop(k, None)
            # (one of the type the unit carries gives its rounds as the unit walks over it: that is all there is to take.
            # (Else it goes on to change its weapon for the empty one, 230 ticks, and stood with a dry one)
            has = sum(n or 0 for n in s.get("rounds") or ())
            if t["held"] is None and "had" in t and has >= t["had"] + 20:
                self.log("t%d %d rounds taken at %s" % (tick, has - t["had"], self.where(pos)))
                self.way_back(t, pos, tick)
                t = s.pop("take") and None
                self.send(["+0 stick left 0 0"])
                return False
        if not t:
            now, other = s.get("rounds") or (None, None)
            if self.o["take"] and now == 0 and other and self.calm(tick) and tick - s.get("swapped", -1000) >= 60:
                # (a dry weapon in hand and no enemy: the other one, before the next fight begins)
                s["swapped"] = tick
                self.send(["+0 press y-button 4t"])
            calm = self.calm(tick)
            # (on board of the platform the one that bursts, in the second place, is as good as dry: it is not fired there)
            bursts = s.get("on_deck") is not None and s.get("blast") not in (None, -1, s.get("weapon")) and now is not None
            spare = calm and (bool(now) and other == 0 and now <= self.o["take_under"] or bursts)
            if not self.o["take"]:
                return False
            # (with none left at all, without waiting for the shield: a run's fallen enemies' weapons had none either,
            # five times over, and it went from volume 41 to 40's group and on with blows alone)
            way = self.arms(tick, pos) if self.short() and (
                calm or self.dry() and tick - s.get("hit_at", -10000) > 60) else None
            if way:
                t = s["take"] = {"t0": tick, "place": way[-1], "via": way[:-1], "back": s.pop("arms_back", ()), "walks": 0, "tries": 0, "held": None,
                                 "spare": now > (other or 0), "had": now + (other or 0)}
                self.send(["+0 stick left 0 0"])
                s.pop("pending", None)
                self.log("t%d %d rounds left: to the weapons kept at %s, %.1f away" % (
                    tick, now + (other or 0), self.where(way[-1]), dxy(way[-1], pos)))
        if not t:
            if not (spare or self.dry()):
                return False
            near = [x for x in s.get("fallen", []) if x[1] <= tick and dxy(x[0], pos) <= 7.0 and
                    abs(x[0][2] - pos[2]) <= 0.5 and all(math.dist(x[0], q) > 2.0 for q in s.get("seat_bad", ())) and
                    (s.get("fourth") or "origin" not in s or all(dxy(self.frame(x[0]), q) > r for *q, r in NO_FLOOR)) and
                    not (s.get("seventh") and GANGWAY7[0] <= x[0][0] <= GANGWAY7[1] and GANGWAY7[2] <= x[0][1] <= GANGWAY7[3] and
                         x[0][2] >= GANGWAY7[4])]
            if not near:
                return False
            x = min(near, key=lambda x: dxy(x[0], pos))
            s["fallen"].remove(x)
            t = s["take"] = {"t0": tick, "place": x[0], "walks": 0, "tries": 0, "held": None, "spare": spare, "bursts": bursts}
            if s.get("on_deck") is not None:
                s["due"] = s.get("fronts", 0) + 1       # (and back to the stand after it)
            self.send(["+0 stick left 0 0"])
            s.pop("pending", None)
            self.log("t%d %s dry: to where an enemy fell, %s, %.1f away" % (
                tick, "the second weapon bursts, as good as" if bursts else "the second weapon is" if spare else "both weapons are",
                self.where(x[0]), dxy(x[0], pos)))
        pend = s.get("pending")
        if pend and tick < pend["t0"] + pend["n"] + 5:
            return True
        s.pop("pending", None)
        if tick < t.get("changed", -1000) + 40:
            return True
        if t["held"] is not None:
            if tick < t["held"] + 40:
                return True
            if s.get("weapon") != t["weapon"] or (s.get("rounds") or (0, 0))[0]:
                self.log("t%d a weapon taken at %s, rounds %s" % (
                    tick, self.where(pos), (s.get("rounds") or (None,))[0]))
                s["fresh"], s["fresh_bursts"] = s.get("weapon"), 0
                if t.get("bursts"):
                    s["blast"] = -1
                if s.get("fifth") and 0 < ((s.get("rounds") or (0,))[0] or 0) <= 8 and not s.get("energy"):
                    s["blast"] = s.get("weapon")
                self.way_back(t, pos, tick)
                s.pop("take")
                return False
            t["held"], t["tries"], t["walks"] = None, t["tries"] + 1, 4
            if t["tries"] >= 3:
                self.log("t%d no weapon taken at %s" % (tick, self.where(pos)))
                self.way_back(t, pos, tick)
                s.pop("take")
                return False
        via = t.get("via")
        while via and (dxy(pos, via[0]) <= 0.45 or t["walks"] >= 5):
            via.pop(0)
            t["walks"] = 0
        if via:
            t["walks"] += 1
            self.push(pos, fw, via[0], max(4, min(40, int(dxy(pos, via[0]) / SPEED) + 2)), tick, "away")
            return True
        k = t["tries"]
        spot = (t["place"][0] + (0.0, 0.7, -0.7)[k], t["place"][1] + (0.0, 0.4, -0.4)[k])
        d = dxy(pos, spot)
        if d > 0.4 and t["walks"] < 6:
            t["walks"] += 1
            self.push(pos, fw, spot, max(4, min(40, int(d / SPEED) + 2)), tick, "away")
            return True
        if t.pop("spare", False):
            # (the button changes the weapon in hand for the one on the floor: the dry one into the hand first)
            self.send(["+0 press y-button 4t"])
            t["changed"] = tick
            return True
        self.send(["+0 press x-button 30t"])
        t["held"], t["weapon"] = tick, s.get("weapon")
        return True

    def way_back(self, t, pos, tick):
        """From a weapon the level keeps back by the places it was come to by, where the walk goes on (a run
        pushed from the northern row at volume 40's first place, 5.7 off through the room's wall)."""
        back = list(t.get("back") or ())
        if not back:
            return
        k = min(range(len(back)), key=lambda i: dxy(back[i], pos))
        self.s["return"], self.s["return_from"] = [tuple(q) for q in back[k:]], tick

    def hunt(self, seconds, tick, pos, fw, reach):
        """The walk at the nearest enemy within reach, where a script waits for a group to fall: at the
        place it stood when it was chosen, by a straight walk and then the search, for 900 ticks at most or until
        the unit is there or the enemy gone. True while it walks; the fight takes over when one is near."""
        s = self.s
        h = s.get("hunted")
        foes = [a for a in self.wanted([a for a in s.get("actors") or () if self.enemy(a[2])]) if math.dist(a[3], pos) <= reach and
                math.dist(a[3], s.get("spent", {}).get(a[0], (1e9, 0.0, 0.0))) > 0.5]
        room = ROOMS7.get(self.goals[s["goal"]]) if s.get("seventh") and "goal" in s else None
        if room:
            foes = [a for a in foes if a[3][2] - pos[2] <= max(2.5, HIGH.get(self.goals[s["goal"]], 0.0)) and room[0] <= a[3][0] <= room[1] and room[2] <= a[3][1] <= room[3]]
        elif s.get("sixth"):
            # (none that flies over the lower room, nor one in the openings of its sides, whose floors end over nothing: a run
            # went under one at its start, 10 up, out of the north side and down)
            foes = [a for a in foes if a[3][2] - pos[2] <= 3.0 and abs(a[3][1]) <= 8.8]
        if h and (not 0 <= tick - h["t0"] <= 900 or not any(a[0] == h["who"] for a in foes)):
            self.reset_walk()
            h = None
        if h is None:
            if not foes:
                return False
            tried = s.setdefault("hunts", {})
            a = min(foes, key=lambda a: math.dist(a[3], pos) + 4.0 * abs(a[3][2] - pos[2]) + 10.0 * tried.get(a[0], 0))
            tried[a[0]] = tried.get(a[0], 0) + 1
            self.reset_walk()
            p = a[3]
            h = s["hunted"] = {"t0": tick, "who": a[0], "box": (
                (1.0, 0.0, 0.0), (0.0, 1.0, 0.0), (0.0, 0.0, 1.0), (p[0] - 1.0, p[1] - 1.0, p[2] - 1.0),
                (2.0, 2.0, 2.0)), "way": self.hunt_way(p, pos)}
            self.log("%.1f s t%d: to the enemy %d (squad %s) at %s, %.1f away, from %s%s" % (
                seconds, tick, a[0], a[1], self.where(p), math.dist(p, pos), self.where(pos),
                ", by a planned way" if h["way"] else ""))
        if self.approach("hunt", h["box"], pos, fw, tick, seconds, {"hunt": h["way"]} if h.get("way") else None):
            self.reset_walk()
        return True

    def hunt_way(self, p, pos):
        """Of the fourth level's planned ways to where enemies stand (HUNTS4; the sixth's to its ring, HUNTS6, and the
        seventh's into its core, HUNTS7), the one with a
        place nearest the unit that comes within 4 of p (a height counting four times), up to that place; None where that is its last."""
        seventh = self.s.get("seventh") and "goal" in self.s and self.goals[self.s["goal"]] == "core7"
        if not self.s.get("fourth") or self.s.get("sixth") and not seventh and (p[2] < 41.9 or pos[2] > 41.9):
            return None
        ways = []
        for way in HUNTS7 if seventh else () if self.s.get("seventh") else HUNTS6 if self.s.get("sixth") else HUNTS4:
            k = self.nearest_point(way, p)
            if self.off_place(way[k], p) < 4.0:
                ways.append(way[:k + 1])
        if not ways:
            return None
        way = min(ways, key=lambda w: self.off_place(w[self.nearest_point(w, pos)], pos))
        return way if self.nearest_point(way, pos) < len(way) - 1 else None

    def fight_end(self, tick, why):
        f = self.s.get("fight")
        if f and f.get("on"):
            f["on"] = False
            f.pop("aim", None)
            if self.s.get("trigger"):
                self.s["trigger"] = False
                self.send(["+0 up right-trigger"])
            f["rest_until"], f["ended"] = tick + self.o["fight_rest"], tick
            f.pop("push", None)
            step = f.pop("step", None)
            # (a retreat's first push has been sent when the shield ends the fight: that stick is left to it)
            self.send(["+0 stick right 0 0"] + (["+0 stick left 0 0"] if step and why != "the shield is low" else []))
            now = [a for a in self.s.get("actors") or () if self.enemy(a[2])]
            self.log("t%d the fight ends (%s): %d ticks, %d bursts (%.2f of body and shield taken), %d blows, %d steps "
                     "away, %d look pushes; enemies read %d at its start, "
                     "%d now, its last target's record %s; a look push turns (degrees a tick) %s" % (
                         tick, why, tick - f["since"], f["bursts"], f.get("harm", 0.0), f.get("blows", 0),
                         f.get("steps", 0), f["pushes"], f.get("foes0", 0), len(now),
                         "in use" if any(a[0] == f.get("target") for a in now) else "gone",
                         ", ".join("%s %.1f" % (k, v) for k, v in sorted(f["rate"].items()))
                         if self.look is None else "by the rule; %s" % self.rule_held(f)))

    @staticmethod
    def rule_held(f):
        """How much of what the rule says a fight's pushes turned the view, the middle one of each axis."""
        due, words = f.pop("due", None) or [], []
        for k, name in enumerate(("to the side", "up")):
            got = sorted(did / long for axis, long, did in due if axis == k)
            words.append("%s %s of %d" % (name, "%.2f" % got[len(got) // 2] if got else "-", len(got)))
        return "of what it says, " + ", ".join(words) + "; on the target in %d samples; %d steps to the side, %.2f of its own body and shield lost" % (
            f.pop("aimed", 0), max(0, (f.get("dodges") or 0) - 1), f.get("lost", 0.0))

    @staticmethod
    def step_judge(f, pos, tick):
        """The fight's last step once it is over: where it moved nothing, the next goes another way."""
        st = f.get("step")
        if st and tick >= st["t0"] + (DODGE if st.get("dodge") else 10):
            stuck = dxy(pos, st["from"]) < 0.2
            if st.get("dodge"):
                f["side"] = -f.get("side", 1) if stuck else f.get("side", 1)
            elif st.get("aside"):
                f["aside"] = -st["aside"] if stuck else st["aside"]
            else:
                f["blocked"] = (f.get("blocked", 0) + 1) % 4 if stuck else 0
            f.pop("step")

    def footing(self, pos, way, reach=0.6):
        """Whether a step of 0.6 from pos along way (radians, in the world) ends on floor the unit has walked, before a
        goal of EDGES: within 0.5 of a place of its trail. True before any other. On the bridge before the platform and on
        the platform a step of reach (a side step goes 1.1: a run went over the rim with its shield at 0.91)."""
        if self.s.get("sixth"):
            x, y, z = self.frame((pos[0] + reach * math.cos(way), pos[1] + reach * math.sin(way), pos[2]))
            at = self.swung((x, y, z + START6[2]), True)
            if self.s.get("seventh") and 91.0 < at[2] < 95.0:
                return top_floor(*at[:2])
            if self.brink((x, y, z + START6[2])):
                return under_core(x, y)
            for (x0, x1, y0, y1, low), (a0, a1, b0, b1) in NARROW7 if self.s.get("seventh") else NARROW6:
                if x0 <= x <= x1 and y0 <= y <= y1 and z + START6[2] >= low:
                    return a0 <= x <= a1 and b0 <= y <= b1
            return True
        if self.s.get("later"):
            return self.later_footing(pos, way, reach)
        if "goal" not in self.s or self.goals[self.s["goal"]] not in EDGES:
            return True
        to = (pos[0] + 0.6 * math.cos(way), pos[1] + 0.6 * math.sin(way))
        if self.goals[self.s["goal"]] == "aboard5":
            to = (pos[0] + reach * math.cos(way), pos[1] + reach * math.sin(way))
            # (by the floor itself: a step beside the trail is a place of it at the next one, and so a run went
            # back off the platform's front, five of its six beaten and its shield full)
            if self.s.get("on_deck") is not None:
                at = self.body_frame(to + (pos[2],))
                if at is not None and at[2] >= 3.8:
                    return -3.6 <= at[0] <= 2.2 and abs(at[1]) <= 0.6          # (its roof)
                return at is not None and (at[2] < 2.7 or -1.5 <= at[0] <= 4.9 and abs(at[1]) <= 1.9)
            at = self.frame(to + (pos[2],))
            if at[0] >= 1072.0:
                return 1072.5 <= at[0] <= 1077.45 and (637.9 if reach > 0.6 else 637.4) <= at[1] <= 643.0
        return any(dxy(to, p) <= 0.5 and abs(p[2] - pos[2]) <= 0.6 for p in self.s.get("trail") or ())

    def step_back(self, f, place, pos, yaw, tick):
        """The move stick's line for a step away from an enemy at place, 10 ticks long; the stick let go where no
        way of three has a footing."""
        away = math.atan2(pos[1] - place[1], pos[0] - place[0])
        turn = (0.0, 90.0, -90.0, 0.0)[f.get("blocked", 0)]
        turns = [t for t in (turn, 0.0, 90.0, -90.0) if self.footing(pos, away + math.radians(t))]
        if not turns:
            return "stick left 0 0"
        off = away + math.radians(turns[0] - yaw)
        f["step"] = {"t0": tick, "from": pos, "way": away + math.radians(turns[0])}
        f["steps"] = f.get("steps", 0) + 1
        return "stick left %.3f %.3f" % (-math.sin(off), math.cos(off))

    def fight(self, seconds, tick, pos, fw, stand=False):
        """With actors read and an enemy within fight_range (and the shield hit in the last 150 ticks) or
        within fight_near: the walk stops (the steps not made yet dropped), and each sample makes one push
        of the look stick at the nearest enemy (look_push), sideways first, then up or down; with the view
        within 6 degrees of it (more for a near one) and no friend nearer in that line, the trigger is held
        15 ticks, or a blow struck at one within the melee option's reach; from one nearer than step_away the
        unit steps back while it turns. After swap_bursts bursts at one target it takes the other weapon. It
        ends with no enemy in range for three samples, with the shield not hit for 250 ticks (an enemy behind
        a wall), or after fight_max ticks; then fight_rest ticks of the walk, cut short by a hit with an enemy
        within fight_near, or the goal's own NEAR (and not kept at all with stand set: the fight from a
        retreat's end, where the unit is still hit). True while it fights."""
        s = self.s
        if not self.o["fight"] or s.get("team") is None:
            return False
        f = s.setdefault("fight", {})
        if f.get("since", 0) > tick or (f.get("push") or {}).get("t0", 0) > tick or \
                (f.get("step") or {}).get("t0", 0) > tick:
            # (ticks of a later game time, the level set back since: only what the pushes taught is kept)
            f = s["fight"] = dict((k, f[k]) for k in ("rate", "sign") if k in f)
            for k in ("hit_at", "actors_at", "threw", "swapped"):
                if s.get(k, 0) > tick:
                    s.pop(k)
            for k in ("spent", "fallen", "take", "fresh"):
                s.pop(k, None)
            self.send(["+0 stick right 0 0"])
        self.look_state()
        # (a stand with the view on the floor is over with the first hit: the view level first; not in a fight
        # that is on, whose own pushes lift it: a run stood 200 ticks under fire in volume 2's room
        # while the fight turned its view up at two enemies 2.3 above it and this turned it level again)
        # (by the game's own rule the fight's pushes go both ways at once and are made again at each sample)
        rule = self.look is not None
        if not rule and not f.get("on") and s.get("hit_at", -10000) >= tick - 100 and not self.risen(fw, tick):
            return True
        yaw, pitch = s.get("view") or self.view(fw) if rule else self.view(fw)
        if not (rule and f.get("on")) and self.look_judge(tick, yaw, pitch):
            return bool(f.get("on"))
        foes = sorted((math.dist(a[3], pos), a) for a in self.wanted([a for a in s.get("actors") or () if self.enemy(a[2])]))
        high = HIGH.get(self.goals[s["goal"]], 3.0) if "goal" in s else 3.0
        if "goal" in s and self.goals[s["goal"]] == "aboard5":
            high = 1.2 if s.get("on_deck") is not None else 2.4         # (its two floors are 1.8 apart)
        early = self.early()
        foes = [(d, a) for d, a in foes if d <= (FAR if early else self.o["fight_range"]) and abs(a[3][2] - pos[2]) <= high and
                math.dist(a[3], s.get("spent", {}).get(a[0], (1e9, 0.0, 0.0))) > 0.5]
        if "goal" in s and self.goals[s["goal"]] in ("last", "aboard5") and self.dry():
            # (with nothing to fire a fight 3 away does nothing: the walk to it first, for the blows)
            foes = [x for x in foes if x[0] <= 2.2]
        elif "goal" in s and self.goals[s["goal"]] in RUN_DRY and (self.dry() or s.get("plate7") and dxy(pos, LIFT7) > 2.5):
            foes = [x for x in foes if x[0] <= 1.2]         # (at the plate's side: back to its middle first)
        ambush = self.ambush(pos)
        behind = [x for x in foes if not (ambush and x[0] <= AMBUSH_REACH) and self.hidden(x[1], x[0], tick)]
        foes = [x for x in foes if x not in behind]
        # (the target of now counts as seeing the unit for 40 ticks after it last did, and a new one is kept for 60: a
        # sight reads 0 for a sample and is back at the next, and a run swung between two enemies 36, 25,
        # 21 and 26 degrees apart for 80 ticks under fire, and fired nothing)
        sees = [x for x in foes if self.sees(x[1]) or
                x[1][0] == f.get("target") and tick - f.get("sight_at", -1000) <= 40]
        if sees and foes[0][0] > self.o["step_away"]:
            foes = sees + [x for x in foes if x not in sees]
        near = max(self.o["fight_near"], NEAR.get(self.goals[s["goal"]], 0.0) if "goal" in s else 0.0,
                   AMBUSH_REACH if ambush else 0.0, FAR if early and sees else 0.0)
        if "goal" in s and self.goals[s["goal"]] in UNDYING and not any(
                (s.get("dev", {}).get(n) or 0.0) >= 0.3 for n in (445, 446)):
            foes = [x for x in foes if x[0] <= self.o["step_away"] or x[1][1] not in UNDYING_SQUADS]
        hard = ARMOURED.get(self.goals[s["goal"]], ()) if "goal" in s else ()
        foes = [x for x in foes if x[0] <= self.o["step_away"] or x[1][1] not in hard]
        if "goal" in s and self.goals[s["goal"]] in DASH:
            foes = [(d, a) for d, a in foes if a[3][2] - pos[2] <= DASH[self.goals[s["goal"]]][0]]
        if not f.get("on"):
            hit = tick - s.get("hit_at", -10000) <= 150
            # (the rest after a fight is cut short by a hit since its end with an enemy within fight_near:
            # a run walked on through its rest with three of them 0.7 to 1.3 away)
            # (nor with one within fight_close, hit or not: a run walked on through its rest with
            # one 1.6 behind it and was dead within a second, its shield full in the last sample. A blow from
            # behind seems to kill at once; that is read from the runs, not from the game's source)
            rest = tick < f.get("rest_until", 0) and not stand and not ambush and not (
                foes and (foes[0][0] <= self.o["fight_close"] or
                          foes[0][0] <= near and s.get("hit_at", -10000) > f.get("ended", 0)))
            # (three or more in range that see the unit: before the first hit, from where it stands)
            crowd = len([x for x in foes if x in sees]) >= self.o["crowd"] > 0
            if not foes or rest or not (hit or foes[0][0] <= near or crowd):
                return False
            for k in ("push", "step", "blow", "blocked", "held", "said", "throws", "charges", "walled", "harm", "left",
                      "dry", "harm_at", "aim", "seen", "speed", "due", "aimed", "down", "aim_tick", "dodges",
                      "home", "vit0", "lost", "side", "moves", "hold", "tap"):
                f.pop(k, None)
            f.update({"on": True, "since": tick, "bursts": 0, "pushes": 0, "none": 0, "at_it": 0, "blows": 0,
                      "steps": 0,
                      "foes0": len([a for a in s.get("actors") or () if self.enemy(a[2])])})
            self.send(["+0 drop", "+0 stick left 0 0", "+0 stick right 0 0"])
            s.pop("pending", None)
            s.pop("climb", None)
            s.pop("rested", None)
            self.log("%.1f s t%d: a fight begins at %s: %d enemies within %.1f, the nearest %.1f away%s" % (
                seconds, tick, self.where(pos), len(foes), FAR if early else self.o["fight_range"], foes[0][0],
                ", the shield hit" if hit else ""))
        # (a fight that takes of its target is not broken off by time: a run left one at 0.36 with 60 rounds
        # in hand, its own shield not hit for 250 ticks, and had it back at 1.18 each of eight times)
        good = bool(foes) and tick - f.get("harm_at", -10000) <= 120
        if tick - f["since"] > self.o["fight_max"] * (3 if good else 1):
            self.fight_end(tick, "its most ticks")
            return False
        if tick - f["since"] >= 100 and tick - s.get("hit_at", -10000) > 250 and not good and \
                (not foes or foes[0][0] > near):
            self.fight_end(tick, "the shield not hit for 250 ticks")
            return False
        waves = "goal" in s and self.goals[s["goal"]] in WAVES
        if self.o["fight_well"] and not waves and foes and foes[0][0] > self.o["step_away"] and \
                tick - max(f["since"], f.get("harm_at", 0)) >= self.o["fight_well"] and \
                (s.get("vit_now") or (0, 0, 0, 0))[3] >= 0.8:
            # (a run fired 98 bursts in 400 ticks at one 3.5 away, its shield whole, at 2.2
            # ticks a second. Not while the bursts do harm: a run left a good fight in the doorway before
            # volume 17's floor so, its shield at 0.85, and walked in among the four it was firing at)
            self.fight_end(tick, "the shield holds")
            return False
        if not foes:
            self.fallen(f, tick)
            f["none"] += 1
            if f["none"] >= 3 or behind:
                self.fight_end(tick, "%d near, none that sees the unit" % len(behind) if behind else "no enemy near")
                return False
            return True
        f["none"] = 0
        self.fallen(f, tick)
        d, a = foes[0]
        # the last target is kept unless another is much nearer (a run, just inside volume 2,
        # kept its target of the fight before, 7.2 away, with one coming up behind it 2.4 away, and the game
        # put it back to its save a few ticks later with its shield at 0.94)
        for dd, aa in sees if sees and foes[0][0] > self.o["step_away"] else foes:
            if aa[0] == f.get("target") and (dd <= max(1.5 * foes[0][0], min(near, 2.0 * foes[0][0])) or
                                             tick - f.get("picked", -1000) <= 60 and dd <= 2.0 * foes[0][0]):
                d, a = dd, aa
        if d > self.o["step_away"] and "goal" in s and self.goals[s["goal"]] == "aboard5":
            # (by the platform the nearly beaten first, up to 2.5 farther off: a run turned from one at 0.28
            # to whole ones for 600 ticks, and had the fire of all six)
            weak = [x for x in foes if x[0] <= foes[0][0] + 2.5 and len(x[1]) > 5 and x[1][5] is not None and x[1][5] <= 0.8]
            if weak:
                d, a = min(weak, key=lambda x: x[1][5] + (0.0 if x[1][0] == f.get("target") else 0.2))
        if self.sees(a):
            f["sight_at"] = tick
        if f.get("target") != a[0]:
            f["picked"] = tick
            f["target"], f["at_it"], f["target_at"], f["worked"] = a[0], 0, None, 0
            f["dry"], f["left"] = 0, None
        f["place"] = a[3]
        # (whether the bursts do it harm: its body and shield, where they are read, against the last sample's)
        left = a[5] if len(a) > 5 else None
        if left is not None and f.get("left") is not None and left < f["left"] - 0.004:
            f["dry"], f["harm"], f["harm_at"] = 0, f.get("harm", 0.0) + f["left"] - left, tick
            if s.get("fresh_bursts"):
                s["fresh_bursts"] = 0
        f["left"] = left
        # (one that sees the unit is not left alone by a unit whose weapons are dry: that one is gone up to, for a blow;
        # nor one near that hits it: a run let go of the trigger 2.3 from one, and was dead 50 ticks later)
        if self.o["dry"] and left is not None and f.get("dry", 0) >= self.o["dry"] and d > self.o["step_away"] and \
                not (d <= 5.0 and (self.dry() or self.sees(a) and tick - s.get("hit_at", -10000) <= 60)):
            s.setdefault("spent", {})[a[0]] = a[3]
            self.log("t%d actor %d, %.1f away, lost nothing to %d full bursts (its sight of the unit %s): left alone "
                     "while it stays there" % (tick, a[0], d, int(f["dry"]), "-" if a[4] is None else a[4]))
            f["dry"] = 0
            return True
        if not f.get("target_at") or math.dist(a[3], f["target_at"]) > 0.5:
            f["target_at"], f["on_it"] = a[3], 0
        if f["on_it"] >= 8 and tick - s.get("hit_at", -10000) > 250:
            # (a run fired at one that stood 3.0 away for 450 ticks and then again, never hit by
            # it: a body whose record is still in use, or one behind something)
            s.setdefault("spent", {})[a[0]] = a[3]
            self.log("t%d actor %d stood still under %d full bursts and hit nothing: left alone while it stays "
                     "there" % (tick, a[0], int(f["on_it"])))
            return True
        flat = dxy(a[3], pos)
        want_yaw = math.degrees(math.atan2(a[3][1] - pos[1], a[3][0] - pos[0]))
        ey = (want_yaw - yaw + 180.0) % 360.0 - 180.0
        ep = math.degrees(math.atan2(a[3][2] - pos[2] - 0.25, max(flat, 0.3))) - pitch
        # far off up or down (the floor's view just left): the faster push first, not 8 ticks at half deflection
        # at a time (runs took 40 to 110 ticks to come down 40 to 57 degrees)
        if rule:
            return self.aim_and_fire(f, tick, pos, yaw, pitch, d, a, sees)
        if (s.get("tilt") or abs(ep) > 25.0) and self.tilt(pitch + ep, fw, tick):
            # (one this near is stepped back from meanwhile: a run stood under one that came up to
            # 1.3 while its view rose for 34 ticks, and was put back to its save)
            self.step_judge(f, pos, tick)
            if f.get("step") is None and d <= self.o["step_away"] and flat > 0.05:
                self.send(["+0 " + self.step_back(f, a[3], pos, yaw, tick), "+10t stick left 0 0"])
            return True
        lines, held = [], False             # (ticks from now, the line's action)
        # (a near enemy is wide: within 6 degrees, or the angle 0.45 to its side is at its distance)
        if abs(ey) <= max(6.0, math.degrees(math.atan2(0.45, max(flat, 0.1)))) and \
                abs(ep) <= max(8.0, math.degrees(math.atan2(0.3, max(flat, 0.1)))):
            # no friend nearer in the line of fire
            clear = True
            for b in s.get("actors") or ():
                if self.enemy(b[2]) or math.dist(b[3], pos) >= d:
                    continue
                by = math.degrees(math.atan2(b[3][1] - pos[1], b[3][0] - pos[0]))
                if abs((by - yaw + 180.0) % 360.0 - 180.0) <= 10.0:
                    clear = False
            if clear and d <= self.o["melee"] and tick - f.get("blow", -1000) >= 25:
                lines.append((0, "press b-button 4t"))
                f["blow"], f["blows"] = tick, f.get("blows", 0) + 1
            elif clear and len(a) > 4 and a[4] in (0, -1) and f.get("on_it", 0) >= 2:
                f["walled"] = f.get("walled", 0) + 1    # (two bursts at one that does not see the unit, no more)
            elif clear:
                lines.append((0, "press right-trigger 15t"))
                f["bursts"] += 1
                s["pulls"] = s.get("pulls", 0) + 1
                # (a burst holds the trigger 15 ticks; samples come closer than that, so each counts for
                # the ticks since the last one: the first fights changed weapons every 25 ticks)
                full = min(15, max(0, tick - f.get("burst", -1000))) / 15.0
                f["at_it"], f["on_it"] = f.get("at_it", 0) + full, f.get("on_it", 0) + full
                f["worked"], f["dry"] = f.get("worked", 0) + full, f.get("dry", 0) + full
                f["burst"] = tick
                if s.get("fresh") is not None:
                    s["fresh_bursts"] = s.get("fresh_bursts", 0) + full
                now, other = s.get("rounds") or (None, None)
                if now == 0 and other and tick - s.get("swapped", -1000) >= 60:
                    # (read dry, and another carried has rounds: that one)
                    s["swapped"], f["at_it"] = tick, 0
                    lines = [(0, "press y-button 4t")]
                    self.log("t%d the weapon in hand is dry, another has %d rounds: that one" % (tick, other))
                elif self.o["swap_bursts"] and f["at_it"] >= self.o["swap_bursts"] and not (now and other == 0) and \
                        not s.get("blades"):
                    # (the weapon may have run dry: the other one, by the button that changes them; not one with
                    # rounds for one without: a run put away 180 rounds so)
                    f["at_it"] = 0
                    lines = [(0, "press y-button 4t")]
                    self.log("t%d %d bursts at one target: the other weapon" % (tick, self.o["swap_bursts"]))
            crowd = sum(1 for b in s.get("actors") or () if self.enemy(b[2]) and math.dist(b[3], a[3]) <= 2.0)
            mates = [b for b in s.get("actors") or () if not self.enemy(b[2]) and 0.5 < math.dist(b[3], pos) and
                     math.dist(b[3], a[3]) <= 2.5]
            if clear and self.o["throws"] and 2.5 <= d <= 7.0 and crowd >= 2 and not mates and \
                    f.get("throws", 0) < self.o["throws"] and tick - s.get("threw", -1000) >= 90:
                # a grenade at two or more together
                s["threw"], f["throws"] = tick, f.get("throws", 0) + 1
                lines = [(0, "press left-trigger 4t")]
                self.log("t%d a grenade at %d together, %.1f away" % (tick, crowd, d))
            if clear:
                f.pop("held", None)
            else:
                f.setdefault("held", tick)
            held = not clear and tick - f["held"] >= 30
        axis, err = ("x", ey) if abs(ey) > 3.0 else ("y", ep) if abs(ep) > 3.0 else (None, 0.0)
        if axis:
            line, ticks = self.look_push(axis, err, tick, yaw, pitch)
            lines += [(0, line[3:]), (ticks, "stick right 0 0")]
        # a step back from one this near: straight away from it, or to one side and then the other when the
        # last step moved nothing (a wall)
        self.step_judge(f, pos, tick)
        st = f.get("step")
        # one that stands after charge full bursts (the weapons have run dry, or do it no harm): up to it for a blow; at
        # once where both weapons read dry and have done no harm in this fight (a run held the trigger of
        # an empty one for 19 bursts at one 5.0 away, and was dead of it). Not with rounds left and three or more that
        # see the unit: a run walked in among five so, and three of its 25 such walks ended in a set back)
        # (or none by the last two full bursts at this one: a grenade's harm had kept a run at the trigger of two dry
        # weapons for 28 bursts, before volume 2, until it was set back)
        empty = self.dry() and (not f.get("harm") or f.get("dry", 0) >= 2)
        charge = self.o["charge"] and (empty or f.get("worked", 0) >= self.o["charge"]) and d <= 5.0 and \
            abs(a[3][2] - pos[2]) <= 1.0 and (len(sees) < 3 or self.dry()) and \
            (s.get("vit_now") or (0, 0, 0, 0))[3] >= 0.5
        if st is None and charge and d > self.o["melee"] * 0.8 and flat > 0.05 and \
                self.footing(pos, math.radians(want_yaw)):
            off = math.radians(want_yaw - yaw)
            lines += [(0, "stick left %.3f %.3f" % (-math.sin(off), math.cos(off))), (10, "stick left 0 0")]
            f["step"], f["charges"] = {"t0": tick, "from": pos, "aside": f.get("aside", 1)}, f.get("charges", 0) + 1
            if f["charges"] == 1:
                self.log("t%d actor %d stands after %d full bursts%s: up to it for a blow" % (
                    tick, a[0], int(f.get("worked", 0)), ", both weapons dry" if empty else ""))
        elif st is None and not charge and d <= self.o["step_away"] and flat > 0.05:
            lines += [(0, self.step_back(f, a[3], pos, yaw, tick)), (10, "stick left 0 0")]
        elif st is None and held:
            # a friend in the line of fire for 30 ticks: a step to one side, to the other once one moved nothing
            # (a run stood 200 ticks behind two of them with its trigger up while it was shot at)
            side = f.get("aside", 1)
            lines += [(0, "stick left %d 0" % side), (10, "stick left 0 0")]
            f["step"], f["held"] = {"t0": tick, "from": pos, "aside": side}, tick - 15
            f["steps"] = f.get("steps", 0) + 1
        if lines:
            at, out = 0, []
            for k, line in sorted(lines, key=lambda x: x[0]):
                out.append("+0 " + line if k == at else "+%dt %s" % (k - at, line))
                at = k
            self.send(out)
        if tick - f.get("said", -1000) >= 50:
            f["said"] = tick
            self.log("t%d fighting actor %d (squad %s team %d) %.1f away: the view %+.0f degrees off to the side, "
                     "%+.0f up; %d bursts so far; its sight of the unit %s, its body and shield %s; rounds %s, "
                     "another weapon's %s" % (
                         tick, a[0], a[1], a[2], d, ey, ep, f["bursts"],
                         "-" if len(a) < 5 or a[4] is None else a[4], "-" if left is None else "%.2f" % left,
                         *("-" if n is None else n for n in s.get("rounds") or (None, None))))
        return True

    def moving(self, tick, pos):
        """Outside a fight, once the sample's walk or way back is decided: the view and the trigger on the nearest enemy
        within fight_range that sees the unit, while its feet go on along the push that is under way, whose stick is
        turned as the view turns. (Else a unit going back shows its back, and one that walked between two
        fights was fired at for 200 ticks and answered nothing.)"""
        s, g = self.s, self.s.setdefault("going", {})
        pend, fight = s.get("pending") or {}, s.get("fight") or {}
        foes, goal = [], self.goals[s["goal"]] if "goal" in s else None
        # (not on a retreat, until it stands: its feet follow the view as that turns, and a run went back at
        # half its pace, two lives lost, for shots of which one in twenty hit)
        if self.look is not None and self.o["moving"] and goal not in NO_SHOTS and not fight.get("on") and not pend.get("careful") and \
                (s.get("retreat") is None or s.get("retreat_stood") == tick) and \
                not 0 <= tick - s.get("aligning", -1000) <= 25 and \
                s.get("team") is not None and "rush" not in s and not s.get("take") and \
                not self.dry() and "climb" not in s:
            high = HIGH.get(goal, 3.0)
            foes = sorted((math.dist(a[3], pos) * (0.67 if a[0] == g.get("target") else 1.0), a) for a in
                          s.get("actors") or () if self.enemy(a[2]) and self.sees(a) and
                          math.dist(a[3], pos) <= (FAR if self.early() else self.o["fight_range"]) and abs(a[3][2] - pos[2]) <= high and
                          not (goal in UNDYING and a[1] in UNDYING_SQUADS) and
                          a[1] not in ARMOURED.get(goal, ()) and
                          math.dist(a[3], s.get("spent", {}).get(a[0], (1e9, 0.0, 0.0))) > 0.5)
        now, other = s.get("rounds") or (None, None)
        if foes and now == 0:
            if other and tick - s.get("swapped", -1000) >= 60:
                s["swapped"] = tick
                self.send(["+0 press y-button 4t"])
            foes = []
        if not foes:
            if g.get("since") is not None and tick - g.get("last", tick) > 10:
                if s.get("trigger") and not fight.get("on"):
                    s["trigger"] = False
                    self.send(["+0 up right-trigger"])
                if g.get("n", 0) >= 5:
                    self.log("t%d fired on the move for %d ticks: %.2f of body and shield taken; %s" % (
                        tick, g["last"] - g["since"], g.get("harm", 0.0), self.rule_held(g)))
                s["going"] = {k: g[k] for k in ("slow",) if k in g}
            elif s.get("trigger") and not fight.get("on"):
                s["trigger"] = False
                self.send(["+0 up right-trigger"])
            return False
        a = foes[0][1]
        d, pace = math.dist(a[3], pos), self.ticks_a_second()
        if g.get("since") is None or g.get("last", tick) > tick:
            g.update(since=tick, n=0, harm=0.0, down=tick)
        if g.get("target") != a[0]:
            g.update(target=a[0], left=None)
        left = a[5] if len(a) > 5 else None
        if left is not None and g.get("left") is not None and left < g["left"] - 0.004:
            g["harm"] += g["left"] - left
        g["left"], g["last"], g["n"] = left, tick, g["n"] + 1
        s["moving_at"] = tick
        self.look_state().pop("push", None)
        s.pop("tilt", None)
        yaw, pitch = s.get("view") or self.view(s["fw_seen"])
        if self.stood(g, tick):
            return True
        x, y, long, (ey, ep) = self.aim(g, a, pos, yaw, pitch)
        flat = max(dxy(a[3], pos), 0.1)
        on = abs(ey) <= math.degrees(math.atan2(0.25, flat)) + 1.5 and abs(ep) <= math.degrees(math.atan2(0.3, flat)) + 1.5
        g["aimed"] = g.get("aimed", 0) + (1 if on else 0)
        clear = not self.in_line(math.degrees(math.atan2(a[3][1] - pos[1], a[3][0] - pos[0])), d, pos)
        lines = [(0, "stick right %.3f %.3f" % (x, y)), (long * pace, "stick right 0 0")]
        if clear and on and (not s.get("trigger") or tick - g["down"] < 45 or self.single()):
            if not s.get("trigger"):
                g["down"] = tick
            lines += self.trigger(g, tick, 0)
        elif s.get("trigger"):
            s["trigger"] = False
            lines.append((0, "up right-trigger"))
        over = pend["t0"] + pend["n"] - tick if pend else 0
        if over > 0:
            way = math.atan2(pend["target"][1] - pos[1], pend["target"][0] - pos[0]) - math.radians(yaw)
            lines += [(0, "stick left %.3f %.3f" % (-math.sin(way), math.cos(way))), (over, "stick left 0 0")]
        else:
            lines.append((0, "stick left 0 0"))
        self.send_timed(lines, pace, g)
        return True

    def single(self):
        """Whether the weapon in hand is known to fire once a pull of the trigger."""
        return self.s.get("weapon") is not None and self.s.get("pulled", {}).get(self.s["weapon"], 0) >= 2

    def trigger(self, f, tick, fire):
        """The trigger's lines for a sample: held from fire ticks on, or pulled every PULL ticks where the weapon in hand
        fires once a pull. That is told by its rounds: 4 at most gone in two holds of 30 ticks (the others use 10 and more).
        Held for 45 ticks with either kind, in 40 of 96 stretches of a run's fights 3
        rounds went out in 50 ticks, each worth two or three of the other weapon's."""
        s = self.s
        weapon, now, held = s.get("weapon"), (s.get("rounds") or (None,))[0], s.get("trigger")
        s["trigger"] = True
        if not self.single():
            h = f.get("hold")
            if fire > 0:
                f.pop("hold", None)     # (put off again at each sample, it is not held yet)
            elif not held or h is None or h[0] != weapon or None in (weapon, now, h[2]) or now > h[2]:
                f["hold"] = (weapon, tick, now)
            elif tick - h[1] >= 30:
                f["hold"], known = (weapon, tick, now), s.setdefault("pulled", {})
                if now and h[2] - now != 0 and not s.get("energy"):         # (twice, one after the other)
                    known[weapon] = known.get(weapon, 0) + 1 if h[2] - now <= 4 else 0
                if self.single():
                    self.log("t%d %d rounds gone in %d ticks of the trigger held: this weapon fires once a pull" % (
                        tick, h[2] - now, tick - h[1]))
            return [(fire, "down right-trigger"), (fire + 15, "up right-trigger")]
        first = f.get("tap")
        if first is None or not held or not -40 <= first - tick <= 20:
            first = tick + fire
        while first + PULL <= tick:
            first += PULL
        f["tap"] = first
        lines = [] if tick < first + PULL_ON else [(0, "up right-trigger")]
        for k in range(3):
            down = first + k * PULL - tick
            if down + PULL_ON > 0:
                lines += [(max(0, down), "down right-trigger"), (down + PULL_ON, "up right-trigger")]
        return lines

    def send_timed(self, lines, pace, f):
        """Lines given with the ticks from now they are due at, sent in seconds after a drop of what still waits. The
        numbers of the look push's line and of its end's are kept with the aim, for when the runtime made them."""
        at, out = 0.0, ["+0 drop"]
        for k, line in sorted(lines, key=lambda l: l[0]):
            out.append("+0 " + line if k <= at else "+%.3f %s" % ((k - at) / pace, line))
            at = max(at, k)
        last, looks = self.send(out), [i for i, l in enumerate(out) if " stick right " in l]
        if last is not None and len(looks) == 2 and f.get("aim"):
            f["aim"]["lines"] = tuple(last - (len(out) - 1 - i) for i in looks)

    def in_line(self, way, d, pos):
        """Whether a friend stands nearer than d within 10 degrees of that way (degrees round)."""
        for b in self.s.get("actors") or ():
            if not self.enemy(b[2]) and 0.3 < math.dist(b[3], pos) < d and abs((math.degrees(math.atan2(
                    b[3][1] - pos[1], b[3][0] - pos[0])) - way + 180.0) % 360.0 - 180.0) <= 10.0:
                return True
        return False

    def aim(self, f, a, pos, yaw, pitch):
        """The look stick for this sample, by the game's own rule: what is left to turn on both axes to the target's
        middle, where it and the unit will be as the push ends, less what the push before still turns until the script
        is read. As (the stick's x and y, the push's seconds from its start, the degrees off now)."""
        now, pace, held = self.now, self.running_pace(), list(self.look_held)
        # (a step made is read by the game's next frame, and that frame's turn is seen after it)
        frame, cone, made = self.o["aim_frames"] / pace, self.o["aim_cone"], self.s.get("made", {})

        def off(target, eye):
            flat = max(dxy(target, eye), 0.05)
            return ((math.degrees(math.atan2(target[1] - eye[1], target[0] - eye[0])) - yaw + 180.0) % 360.0 - 180.0,
                    math.degrees(math.atan2(target[2] - eye[2] - 0.25, max(flat, 0.3))) - pitch)
        last, f["seen"] = f.get("seen"), (now, a[0], a[3], pos)
        speed = f["speed"] = f.get("speed", (0.0,) * 6) if last and last[1] == a[0] else (0.0,) * 6
        if last and last[1] == a[0] and 0.02 < now - last[0] < 1.0:
            step = [(b - c) / (now - last[0]) for b, c in zip(tuple(a[3]) + tuple(pos), tuple(last[2]) + tuple(last[3]))]
            if f.get("dodges"):
                step[3:] = (0.0,) * 3       # (its own side steps turn round before the push is over: from its stick below)
            if max(abs(v) for v in step) < 8.0:
                speed = f["speed"] = tuple(0.5 * u + 0.5 * v for u, v in zip(speed, step))
        err = off(a[3], pos)
        # what the push before turned since, against the rule, and what it still turns
        was, more, slow = f.get("aim"), [0.0, 0.0], list(f.get("slow") or (self.look.near,) * 2)
        lag = self.s.get("lag", self.o["aim_lag"])
        if was and was.get("lines") and made.get(was["lines"][0]) is not None:
            lag = self.s["lag"] = 0.9 * lag + 0.1 * min(0.5, max(0.0, made[was["lines"][0]] - was["at"]))
        lag += frame
        self.turned = (0.0,) * 7
        if was and 0.0 < now - was["at"] < 1.0:
            first, last_ = (made.get(n) for n in was.get("lines") or (None, None))
            begins = first + frame if first is not None else max(was["at"] + lag, now if was.get("lines") else 0.0)
            ends = last_ + frame if last_ is not None else begins + was["long"]
            ran, left = min(now, ends) - begins, min(now + lag, ends) - max(now, begins)
            if left > 0.0:
                more, held = self.still_turns(was["v"], left, held, err, slow, cone)
            self.turned = (now - was["at"], (first or was["at"]) - was["at"], (last_ or was["at"]) - was["at"],
                           (yaw - was["view"][0] + 180.0) % 360.0 - 180.0, pitch - was["view"][1]) + tuple(was["more"])
            for k in (0, 1):
                if was["v"][k] and ran > 0.0:
                    due = self.look.turn(k, was["v"][k], ran, was["held"][k])
                    did = ((yaw - was["view"][0] + 180.0) % 360.0 - 180.0 if k == 0 else pitch - was["view"][1]) - was["more"][k]
                    did *= 1.0 if was["v"][k] > 0 else -1.0
                    if due >= 3.0:
                        f.setdefault("due", []).append((k, due, did))
                    if due >= 1.5 and was["near"]:
                        # (the game slows the view near a target, its aim help: how much, from the pushes made there; one
                        # tells little, a frame more or less of it is a quarter)
                        slow[k] = min(1.1, max(0.3, 0.85 * slow[k] + 0.15 * did / due))
        long = self.o["aim_least"] / pace
        for _ in range(2):
            # (half a second at the most, and less within 1.5 of it: a sixth of a turn there is a step of either)
            ahead = min(0.5, lag + long) * min(1.0, dxy(a[3], pos) / 1.5) if self.o["lead"] else 0.0
            there = list(x + ahead * v for x, v in zip(tuple(a[3]) + tuple(pos), speed))
            if f.get("moves"):
                there[3:5] = [x + v for x, v in zip(there[3:5], self.drift(f["moves"], now, now + ahead))]
            ex, ey = off(there[:3], there[3:])
            want = ((ex - more[0] + 180.0) % 360.0 - 180.0, ey - more[1])
            close = max(abs(want[0]), abs(want[1])) <= cone
            # (within the cone of the target on both axes the view goes slower: what is left there takes so much more)
            v, long = self.look.push(*(math.copysign(max(0.0, abs(e) - cone) + min(abs(e), cone) / slow[k], e)
                                       for k, e in enumerate(want)), self.o["aim_least"] / pace, held)
        f["aim"] = {"at": now, "v": v, "long": long, "held": tuple(held), "view": (yaw, pitch), "more": tuple(more),
                    "near": close}
        f["slow"] = tuple(slow)
        if self.o["aim_log"] and self.folder:
            with open(os.path.join(self.folder, "aim.tsv"), "a") as out:
                out.write("\t".join("%.3f" % x for x in (now, yaw, pitch, err[0], err[1], want[0], want[1], v[0], v[1],
                                                         long, held[0], held[1], pace, dxy(a[3], pos), slow[0], slow[1], lag) + self.turned) + "\n")
        x, y = self.look.stick(-v[0], v[1])
        return x, y, long, err

    @staticmethod
    def stood(f, tick):
        """Whether the game has not run since the aim's last push. (It stands for up to 10 seconds where a new group comes
        in, and its next frame turns the view by the stick over all of that time: made again at each sample, a push of
        a run's turned it 135 degrees and down to its stop. The push made last is let go meanwhile, by its seconds.)"""
        same, f["aim_tick"] = f.get("aim_tick") == tick, tick
        return same

    @staticmethod
    def drift(moves, since, to):
        """Where the feet go between two times by the steps told (each from its time on until the next one's), as (x, y)."""
        x = y = 0.0
        for k, (at, vx, vy) in enumerate(moves):
            long = min(to, moves[k + 1][0] if k + 1 < len(moves) else to) - max(since, at)
            if long > 0.0:
                x, y = x + long * vx, y + long * vy
        return x, y

    def dodge(self, f, tick, pos, d, a):
        """Under fire from an enemy that is not close, a step to the side, square to the way to it, and the next one back
        over the place it began from (a run stood on one spot for each fight and was hit all the while)."""
        s = self.s
        if f.get("dodges") is None:
            s["fights"] = s.get("fights", 0) + 1
            f["dodges"] = 0 if self.o["dodge"] == 0 or self.o["dodge"] == 2 and s["fights"] % 2 else 1
            f["home"], f["vit0"] = pos, sum((s.get("vit_now") or (0, 0, 1.0, 1.0))[2:4])
        now = sum((s.get("vit_now") or (0, 0, 1.0, 1.0))[2:4])
        f["lost"], f["vit0"] = f.get("lost", 0.0) + max(0.0, f["vit0"] - now), now
        if not f.get("step"):
            f["moves"] = [m for m in f.get("moves", []) if m[0] <= self.now]
        if not f["dodges"] or f.get("step") or d <= self.o["step_away"] or tick - s.get("hit_at", -10000) > 100:
            return
        way = math.atan2(a[3][1] - pos[1], a[3][0] - pos[0])
        # (to the side the place it began at lies on, the other one where it stands there)
        home = math.sin(math.atan2(f["home"][1] - pos[1], f["home"][0] - pos[0]) - way) * dxy(f["home"], pos)
        side = f["side"] = -f.get("side", 1) if abs(home) < 0.35 else (1 if home > 0 else -1)
        way += math.radians(90.0 * side)
        if self.footing(pos, way, 1.15):
            f["step"], f["dodges"] = {"t0": tick, "from": pos, "way": way, "dodge": True}, f["dodges"] + 1
            # (what its feet do from when the step is made, and from when the next one back is likely to be)
            pace = self.running_pace()
            begins = self.now + self.s.get("lag", self.o["aim_lag"]) + max(0.0, self.o["aim_frames"]) / pace
            v = (SPEED * 30.0 * min(1.0, pace / 30.0) * math.cos(way), SPEED * 30.0 * min(1.0, pace / 30.0) * math.sin(way))
            f["moves"] = [m for m in f.get("moves", []) if m[0] < begins][-3:] + [
                (begins, v[0], v[1]), (begins + (DODGE + 3) / pace, -v[0], -v[1])]

    def still_turns(self, v, seconds, held, err, slow, cone):
        """What a push under way turns the view on each axis in the seconds left to it, in steps of a hundredth: slower
        while the target is within the cone. As (degrees, the holds after it)."""
        got, held = [0.0, 0.0], list(held)
        n = max(1, int(seconds * 100.0 + 0.5))
        for _ in range(n):
            close = max(abs(err[0] - got[0]), abs(err[1] - got[1])) <= cone
            for k in (0, 1):
                if v[k]:
                    got[k] += math.copysign(self.look.turn(k, v[k], seconds / n, held[k]), v[k]) * (slow[k] if close else 1.0)
                    held[k] = held[k] + seconds / n if abs(v[k]) >= self.look.threshold else 0.0
        return got, held

    def aim_and_fire(self, f, tick, pos, yaw, pitch, d, a, sees):
        """One sample of a fight with the look stick by the game's own rule: both axes at once, made again at each
        sample; the trigger held for as long as the view is on the target, and from the push's end on where it will be;
        and the steps, blows, throws and changes of weapon of the fight. True."""
        s, pace = self.s, self.running_pace()
        s.pop("tilt", None)
        f.pop("push", None)
        if self.stood(f, tick):
            return True
        self.step_judge(f, pos, tick)
        self.dodge(f, tick, pos, d, a)
        x, y, long, (ey, ep) = self.aim(f, a, pos, yaw, pitch)
        f["pushes"] += 1
        flat = max(dxy(a[3], pos), 0.1)
        way = math.degrees(math.atan2(a[3][1] - pos[1], a[3][0] - pos[0]))
        wide = math.degrees(math.atan2(0.25, flat)) + 1.5
        high = math.degrees(math.atan2(0.3, flat)) + 1.5
        on = abs(ey) <= wide and abs(ep) <= high
        soon = int(math.ceil(long * pace))
        clear, lines, fire = not self.in_line(way, d, pos), [], None
        f["aimed"] = f.get("aimed", 0) + (1 if on else 0)
        # (a weapon of a few rounds that burst, by the fifth level's yard: only with the view on one that sees the unit, and not
        # at arm's length. A run fired two of them round a corner, its view still 20 degrees off, and each cost it its life)
        blast = s.get("blast") is not None and s["blast"] == s.get("weapon")
        blind = blast and s.get("on_deck") is not None or len(a) > 4 and a[4] in (0, -1) and (blast or f.get("on_it", 0) >= 2 and not (
            d <= AMBUSH_REACH and self.ambush(pos))) or blast and d < 2.0
        # (bursts that take of its body and shield are no reason to go up to it, nor to change the weapon)
        left = a[5] if len(a) > 5 else None
        if left is not None and (f.get("left_at") is None or f["left_at"][0] != a[0] or left > f["left_at"][1]):
            f["left_at"] = (a[0], left)
        elif left is not None and f["left_at"][1] - left >= 0.15:
            f["left_at"], f["worked"], f["at_it"] = (a[0], left), 0, 0
        if clear and on and d <= self.o["melee"] and tick - f.get("blow", -1000) >= 25:
            lines.append((0, "press b-button 4t"))
            f["blow"], f["blows"] = tick, f.get("blows", 0) + 1
        elif clear and on and blind:
            f["walled"] = f.get("walled", 0) + 1
        elif clear and on:
            fire = 0
            f["bursts"] += 1
            s["pulls"] = s.get("pulls", 0) + 1
            full = min(15, max(0, tick - f.get("burst", -1000))) / 15.0
            for k in ("at_it", "on_it", "worked", "dry"):
                f[k] = f.get(k, 0) + full
            f["burst"] = tick
            if s.get("fresh") is not None:
                s["fresh_bursts"] = s.get("fresh_bursts", 0) + full
        elif clear and soon <= 8 and not blind and not blast and d > self.o["melee"]:
            fire = soon
        now, other = s.get("rounds") or (None, None)
        # (a dry one is changed at once, not when the view is on the target: 40 to 60 ticks of a fight of 90)
        swap = self.other_weapon(f, tick) if on and clear and fire == 0 or now == 0 and other or \
            blast and s.get("on_deck") is not None else None
        grenade = self.throw(f, tick, pos, d, a) if clear and on else None
        if swap or grenade:
            fire, lines = None, [(0, swap or grenade)]
        if fire == 0 and s.get("trigger") and tick - f.get("down", tick) >= 45 and not self.single():
            fire, f["down"] = None, tick + 1000     # (let go for one sample: a weapon that charges fires then)
        if fire is not None:
            if not s.get("trigger") or f.get("down", tick) > tick:
                f["down"] = tick + fire
            lines += self.trigger(f, tick, fire)
        elif s.get("trigger"):
            s["trigger"] = False
            lines.append((0, "up right-trigger"))
        lines += [(0, "stick right %.3f %.3f" % (x, y)), (long * pace, "stick right 0 0")]
        if clear:
            f.pop("held", None)
        else:
            f.setdefault("held", tick)
        st = f.get("step")
        if st and st.get("dodge") and not clear:
            st = f.pop("step") and None
        empty = self.dry() and (not f.get("harm") or f.get("dry", 0) >= 2)
        # (with rounds left only up to one that is nearly beaten: with this aim bursts that take nothing hit a wall or a
        # shield, and three lives went to the blow of a strong one walked up to)
        charge = self.o["charge"] and (empty or f.get("worked", 0) >= self.o["charge"] and
                                       (left is None or left <= 0.7)) and d <= 5.0 and \
            abs(a[3][2] - pos[2]) <= 1.0 and (len(sees) < 3 or self.dry()) and \
            (s.get("vit_now") or (0, 0, 0, 0))[3] >= 0.5
        # (with nothing left to fire and one at arm's length its blows are all the unit has, whatever its shield: a run
        # stood 1.3 from one for 450 ticks, stepped away 22 times, and of its 10 blows most fell short)
        arm = bool(empty and self.o["charge"] and d <= 2.2 and abs(a[3][2] - pos[2]) <= 1.0)
        charge = (charge or arm) and a[1] not in ARMOURED.get(self.goals[s["goal"]] if "goal" in s else None, ())
        if (st is None or st.get("dodge")) and charge and d > (0.9 if arm else self.o["melee"] * 0.8) and self.footing(pos, math.radians(way)):
            f["step"] = {"t0": tick, "from": pos, "aside": f.get("aside", 1), "way": math.radians(way)}
            f["charges"] = f.get("charges", 0) + 1
            if f["charges"] == 1:
                self.log("t%d actor %d stands after %d full bursts%s: up to it for a blow" % (
                    tick, a[0], int(f.get("worked", 0)), ", both weapons dry" if empty else ""))
        elif st is None and not charge and d <= self.o["step_away"]:
            self.step_back(f, a[3], pos, yaw, tick)
        elif st is None and not clear and tick - f["held"] >= 30:
            side = f.get("aside", 1)
            f["step"], f["held"] = {"t0": tick, "from": pos, "aside": side,
                                    "way": math.radians(yaw - 90.0 * side)}, tick - 15
            f["steps"] = f.get("steps", 0) + 1
        st = f.get("step")
        if st and "way" in st:
            # (its way kept in the world as the view turns)
            off = st["way"] - math.radians(yaw)
            lines += [(0, "stick left %.3f %.3f" % (-math.sin(off), math.cos(off))),
                      (max(1, st["t0"] + (DODGE + 6 if st.get("dodge") else 10) - tick), "stick left 0 0")]
        self.send_timed(lines, pace, f)
        self.said(f, tick, d, a, ey, ep)
        return True

    def said(self, f, tick, d, a, ey, ep):
        """A line on the fight every 50 ticks."""
        if tick - f.get("said", -1000) < 50:
            return
        f["said"] = tick
        left = a[5] if len(a) > 5 else None
        self.log("t%d fighting actor %d (squad %s team %d) %.1f away: the view %+.0f degrees off to the side, "
                 "%+.0f up; %d bursts so far; its sight of the unit %s, its body and shield %s; rounds %s, "
                 "another weapon's %s" % (
                     tick, a[0], a[1], a[2], d, ey, ep, f["bursts"],
                     "-" if len(a) < 5 or a[4] is None else a[4], "-" if left is None else "%.2f" % left,
                     *("-" if n is None else n for n in self.s.get("rounds") or (None, None))))

    def other_weapon(self, f, tick):
        """The change to the other weapon, where the one in hand reads dry and the other does not, or has done
        swap_bursts full bursts at one target: the button's line, or None."""
        s = self.s
        now, other = s.get("rounds") or (None, None)
        if self.burster(tick):
            return "press y-button 4t"
        if now == 0 and other and tick - s.get("swapped", -1000) >= 60:
            s["swapped"], f["at_it"] = tick, 0
            self.log("t%d the weapon in hand is dry, another has %d rounds: that one" % (tick, other))
            return "press y-button 4t"
        if self.o["swap_bursts"] and f["at_it"] >= self.o["swap_bursts"] and not (now and other == 0) and not s.get("blades") and not (
                s.get("on_deck") is not None and s.get("blast", -1) != -1):         # (nor back to one that bursts)
            f["at_it"] = 0
            self.log("t%d %d bursts at one target: the other weapon" % (tick, self.o["swap_bursts"]))
            return "press y-button 4t"
        return None

    def burster(self, tick):
        """On board of the fifth level's platform with a weapon in hand that bursts and rounds in the other one: that one is
        to be taken in hand. (Between its walls a run's own shots killed it twice, 3 from the enemy.) True once in 60 ticks."""
        s = self.s
        if s.get("on_deck") is None or s.get("weapon") is None or s.get("blast", -1) != s["weapon"] or \
                not (s.get("rounds") or (0, 0))[1] or tick - s.get("swapped", -1000) < 60:
            return False
        s["swapped"] = tick
        self.log("t%d on board with a weapon that bursts: the other one, %d rounds" % (tick, s["rounds"][1]))
        return True

    def throw(self, f, tick, pos, d, a):
        """A grenade at two enemies or more together, 2.5 to 7.0 away, or at a strong one, with no friend by them: the
        button's line."""
        s, acts = self.s, self.s.get("actors") or ()
        crowd = sum(1 for b in acts if self.enemy(b[2]) and math.dist(b[3], a[3]) <= 2.0)
        mates = [b for b in acts if not self.enemy(b[2]) and 0.5 < math.dist(b[3], pos) and math.dist(b[3], a[3]) <= 2.5]
        # (or at one alone with most of its body and shield: those are the ones a unit's fire is slow at)
        strong = d >= 3.0 and (a[5] if len(a) > 5 and a[5] is not None else 0.0) >= 1.5
        if s.get("on_deck") is not None and d < 4.5:
            return None         # (between the platform's walls it comes back)
        if not (self.o["throws"] and 2.5 <= d <= 7.0 and (crowd >= 2 or strong) and not mates and
                f.get("throws", 0) < self.o["throws"] and tick - s.get("threw", -1000) >= 90):
            return None
        s["threw"], f["throws"] = tick, f.get("throws", 0) + 1
        self.log("t%d a grenade at %d together, %.1f away" % (tick, crowd, d))
        return "press left-trigger 4t"

    def stand13(self, seconds, tick, pos, fw):
        """Before volume 13: until script global 21 is set and global 37 reads 0 (the door clear; at most
        hold13_max ticks after global 21), stand on the ramp inside volume 12. True while standing."""
        s = self.s
        g21, g37, g19 = s.get("g21"), s.get("g37"), s.get("g19")
        if g21 is None and g37 is None:
            return False                    # (the globals unread: walk on as the waits allow)
        late = g21 and tick >= s.get("g21_at", tick) + self.o["hold13_max"]
        # global 19 is script 335's own end: set once the last of its waves at the door is down (squad 4's
        # count 0, or its other count 2 or less); global 37 only says script 327's reminders are
        # over (its fifth clears it)
        if g21 and (g19 or g37 == 0 or late):
            if s.get("stand_said") != "go":
                s["stand_said"] = "go"
                self.log("%.1f s t%d: global 21 set %d ticks ago, global 19 %s, global 37 %s: to the door from %s" % (
                    seconds, tick, tick - s.get("g21_at", tick), g19, g37, self.where(pos)))
            return False
        if s.get("stand_said") != "stand":
            s["stand_said"] = "stand"
            self.log("%.1f s t%d: global 21 %s, global 37 %s: standing on the ramp" % (seconds, tick, g21, g37))
        pend = s.get("pending")
        if pend and tick < pend["t0"] + pend["n"] + 8:
            return True
        if pend:
            s.pop("pending", None)
        spot = self.unframe(self.o["stand13"])
        d = dxy(pos, spot)
        if d > 0.4 and s.get("stand_walks", 0) < 8:
            s["stand_walks"] = s.get("stand_walks", 0) + 1
            self.push(pos, fw, spot, max(4, min(60, int(d / SPEED) + 2)), tick, "stand")
        else:
            self.rest(fw, tick)
        return True

    def cover(self, pos):
        """The way to the nearest of the goal's known places out of the enemies' sight that a straight walk begins, in
        the world's places (as pos is), or None."""
        s = self.s
        known = COVER.get(self.goals[s["goal"]], ()) if "goal" in s and "origin" in s else ()
        at = self.frame(pos) if known else None
        got = [way for way, (x0, x1, y0, y1, *z) in known if x0 <= at[0] <= x1 and y0 <= at[1] <= y1 and
               (z[0] <= at[2] <= z[1] if z else abs(at[2] - way[0][2]) <= 0.5)]
        if not got:
            return None
        # (not one an enemy stands at, nor by one nearer than the unit is now: a run was sent to the corner
        # behind volume 17's doorway with both of squad 62 in it)
        foes = [self.frame(a[3]) for a in s.get("actors") or () if self.enemy(a[2]) and math.dist(a[3], pos) <= 12.0]
        if foes:
            here = min(math.dist(q, at) for q in foes)
            got = [w for w in got if min(math.dist(q, w[-1]) for q in foes) >= min(4.0, here + 0.5) and
                   min(math.dist(q, p) for q in foes for p in w) >= min(4.0, here) - 1.0]
            if not got:
                return None
        way = [self.unframe(q) + (q[2] + s["origin"][2],) for q in min(got, key=lambda w: dxy(at, w[-1]))]
        # (from beside the last place straight to it, not first back out into the open; a way of three places or more
        # goes round something)
        return way[-1:] if len(way) == 2 and dxy(pos, way[-1]) < dxy(way[0], way[-1]) else way

    def shield(self, seconds, tick, pos, fw):
        """Under shield_low the unit goes back along its own trail (the places it walked with a full shield,
        in the order it walked them, so round walls) to the latest that is retreat_min or more from where it
        is, and stands there until the shield is full again (a run went back to where its shield
        was last full, 1.07 away and still under fire, and died standing there). While it stands,
        a body that drops by 0.2 more sends it on to older places of the trail. True while it does."""
        s = self.s
        vit = s.get("vit_now")
        if not vit:
            return False
        trail = s.setdefault("trail", [])
        full = s.setdefault("trail_full", [])
        if len(full) != len(trail):
            # (a trail kept before the list was: its places were all walked with a full shield)
            full[:] = [True] * len(trail)
        if not s.get("retreat") and (not trail or dxy(pos, trail[-1]) >= 0.5):
            # every place walked (so the way back goes round what the walk went round), and whether the
            # shield was full there
            trail.append(pos)
            full.append(vit[3] >= 0.99)
            del trail[:-120], full[:-120]
        if vit[3] >= 0.99 and not s.get("retreat"):
            s["safe"] = pos
            if full:
                full[-1] = True
        low = DASH[self.goals[s["goal"]]][1] if "goal" in s and self.goals[s["goal"]] in DASH else self.o["shield_low"]
        if 0 <= tick - s.get("run_on", tick + 1) <= 500:
            low = 0.0
        if "goal" in s and self.goals[s["goal"]] in NO_BACK or s.get("on_deck") is not None:
            low = 0.0           # (on board the way it came leads down among them: a run went back there at 0.37)
        if vit[3] < low and not s.get("retreat") and trail:
            # (on the later levels farther where there is such a place: four back were still in plain sight)
            far = [i for i, p in enumerate(trail) if dxy(pos, p) >= (9.0 if s.get("later") else self.o["retreat_min"])] or [
                i for i, p in enumerate(trail) if dxy(pos, p) >= self.o["retreat_min"]]
            safe = [i for i in far if full[i]]
            # (of those the latest that is farther from every enemy read near than the unit is, where there is one:
            # after an earlier retreat and its way forward again the trail doubles back, and a run went
            # "back" from volume 41's edge into the room its enemies stood in)
            foes = [a[3] for a in s.get("actors") or () if self.enemy(a[2]) and math.dist(a[3], pos) <= 12.0]

            def joins(i):
                """Where the way back to the trail's place i begins: the first place after it within 1.2 of the unit (so
                without the loops the trail makes since), or its end."""
                return next((k for k in range(i, len(trail)) if math.dist(trail[k], pos) <= 1.2), len(trail) - 1)
            if foes:
                here = min(math.dist(q, pos) for q in foes)
                away = [i for i in safe if min(math.dist(q, trail[i]) for q in foes) >= here + 1.0]
                # (nor by one: a run, 3.3 from the last one at volume 17's doorway, went back past it, 140 ticks
                # under fire with its back turned, to a place 1 farther off)
                past = [i for i in away or safe if min(math.dist(q, p) for p in trail[i:joins(i) + 1] for q in foes) >=
                        here - 0.6]
                # (none, and no cover: the fight goes on where it stands. The same run went back past volume 42 into the
                # enemy that had hit it from behind)
                if safe and not past and not self.cover(pos):
                    return False
                away = past or away
                safe = away or safe
            ti = safe[-1] if safe else far[-1] if far else 0
            cover = self.cover(pos)
            if dxy(pos, cover[-1] if cover else trail[ti]) <= 0.5:
                return False
            s["retreat"] = tick
            before, turned = self.goals[s["goal"]] if "goal" in s else None, s.setdefault("turned_back", {})
            turned[before] = turned.get(before, 0) + 1
            s["retreat_body"] = vit[2]
            s["retreat_i"] = ti
            s.pop("retreat_last", None)
            s.pop("retreat_stood", None)
            s.pop("retreat_from", None)
            way = trail[ti:joins(ti) + 1]
            s["retreat_path"] = [p for p in way[::-1] if dxy(p, pos) > 0.5 or p is trail[ti]]
            s["retreat_back"] = list(way) + [pos]
            s["retreat_cover"] = bool(cover)
            if cover:
                s["retreat_path"], s["retreat_back"] = list(cover), cover[::-1] + [pos]
            for k in ("return", "return_last", "return_stuck", "return_from"):
                s.pop(k, None)
            sr = s.get("search")
            if sr:
                k = (self.cell_of(sr, pos), self.floor_of(sr, pos))
                sr["fails"][k] = sr["fails"].get(k, 0) + 2
            self.send(["+0 stick left 0 0"])
            for k in ("pending", "climb"):
                s.pop(k, None)
            to = cover[-1] if cover else trail[ti]
            self.log("%.1f s t%d: shield %.2f at %s: %s %s, %.2f away, by %d places" % (
                seconds, tick, vit[3], self.where(pos), "out of sight at" if cover else "back along the trail to",
                self.where(to), dxy(pos, to), len(s["retreat_path"])))
            self.retreat_step(tick, pos, fw)
            return True
        if s.get("retreat"):
            pend = s.get("pending")
            if pend and tick < pend["t0"] + pend["n"] + 5:
                return True
            s.pop("pending", None)
            # (a shield that is full again on the way back ends the retreat there: a run went on back for
            # 310 ticks with its shield full, down off the landing it had to climb again)
            if vit[3] < 0.95 and tick - s["retreat"] <= 900 and self.retreat_step(tick, pos, fw):
                return True
            if vit[3] >= 0.95 or tick - s["retreat"] > 900:
                back = s.pop("retreat_back", None) or []
                if back:
                    k = min(range(len(back)), key=lambda i: dxy(pos, back[i]))
                    s["return"], s["return_from"] = back[k + 1:], tick
                self.log("t%d shield %.2f at %s: forward again by %d places of the trail" % (
                    tick, vit[3], self.where(pos), len(s.get("return") or ())))
                s.pop("retreat", None)
                s.pop("retreat_stood", None)
                return False
            # (not one on the way to a known cover: before volume 21 a run was sent on from there to a
            # place of its trail, 10.7 down among those that shot at it)
            if vit[2] < s.get("retreat_body", 1.0) - 0.2 and not s.get("retreat_cover"):
                s["retreat_body"] = vit[2]
                ti = s.get("retreat_i", 0)
                older = [i for i in range(ti) if dxy(trail[i], trail[ti]) >= 1.0 and full[i]] \
                    if ti < len(trail) else []
                if older:
                    s["retreat_i"] = older[-1]
                    s["retreat_path"] = trail[older[-1]:ti][::-1]
                    self.log("%.1f s t%d: body %.2f still falling at %s: further back to %s by %d places" % (
                        seconds, tick, vit[2], self.where(pos), self.where(trail[older[-1]]),
                        len(s["retreat_path"])))
                    self.retreat_step(tick, pos, fw)
                    return True
            if "goal" in s and self.goals[s["goal"]] in UNDYING and tick - s.get("hit_at", -10000) <= 60 and \
                    s.get("retreat_from", tick) <= tick - 60 and not (s.get("fight") or {}).get("on") and not any(
                        self.enemy(a[2]) and math.dist(a[3], pos) <= self.o["step_away"] for a in s.get("actors")
                        or ()):
                # (still hit there by squads that cannot die, which are not fired at: on along the way, with no retreat
                # for 500 ticks. A run stood so before volume 17 for 500 ticks, until it was dead)
                self.log("%.1f s t%d: shield %.2f, still hit at %s by those that cannot die: on" % (
                    seconds, tick, vit[3], self.where(pos)))
                for k in ("retreat", "retreat_stood", "retreat_from", "retreat_back", "retreat_path", "return",
                          "hint_i", "hint_line"):
                    s.pop(k, None)
                s["run_on"] = tick
                return False
            # (standing at the retreat's end with nowhere further back, its body still falling and its bursts doing
            # no harm: on along the way at a run. A run had come down 2.0 off the floor its trail was on, so
            # no place of that could be reached; it stood in the open on the way to volume 35 for 270 ticks, until it
            # was dead, two of the three that hit it 10 and 12 away)
            if "retreat_from" in s and tick - s["retreat_from"] >= 60 and tick - s.get("hit_at", -10000) <= 60 and \
                    vit[2] <= s.get("stood_body", 0.0) - 0.15 and \
                    tick - (s.get("fight") or {}).get("harm_at", -10000) > 60 and not any(
                        self.enemy(a[2]) and math.dist(a[3], pos) <= self.o["step_away"] for a in s.get("actors")
                        or ()):
                self.run_for(seconds, tick, pos, "body %.2f, still falling at the retreat's end" % vit[2], 400)
                return False
            # (standing at the retreat's end: play() may fight from here)
            if "retreat_from" not in s:
                s["retreat_from"], s["stood_body"] = tick, vit[2]
            s["retreat_stood"] = tick
            return True
        return False

    def rush(self, seconds, tick, pos, goal, gb):
        """Whether the unit is on the last stretch to a goal of RUSH, which it runs through without a fight or a
        way back: begun with 0.6 of the shield or more (from a retreat's end with all of it), for 900 ticks at most, and
        not again for 100 after that (a run was cut off after 600, 0.5 before volume 31 with 0.77 of it).
        Also while a run from a retreat's end lasts (shield)."""
        s = self.s
        for k in ("rush", "rushed"):
            if s.get(k, 0) > tick:
                s.pop(k)                    # (a later game time, the level set back since)
        if goal in PLATFORM and "origin" in s:
            (x0, x1, y0, y1), high, most = PLATFORM[goal]
            at = self.frame(pos)
            if not (x0 <= at[0] <= x1 and y0 <= at[1] <= y1 and at[2] <= high):
                s.pop("low_at", None)
            elif tick - s.setdefault("low_at", tick) >= most and "rush" not in s:
                s["low_at"] = tick
                self.run_for(seconds, tick, pos, "%d ticks on the platform at its lower end" % most, 200)
                return True
        if goal in ARMOURED and "origin" in s and "rush" not in s and not s.get("take") and \
                tick - s.get("rushed", -10000) >= 60 and (s.get("vit_now") or (0, 0, 0, 0))[3] >= 0.7:
            hard = [a[3] for a in s.get("actors") or () if self.enemy(a[2]) and a[1] in ARMOURED[goal] and
                    math.dist(a[3], pos) <= 9.0]
            at = self.frame(pos)
            left = [w for w in HINTS.get(goal, ()) if w[0] > at[0] + 1.0]
            if hard and left:
                to = self.unframe(left[0])
                size = max(dxy(to, pos), 0.01)
                ux, uy = (to[0] - pos[0]) / size, (to[1] - pos[1]) / size
                def in_way(q):
                    x, y = q[0] - pos[0], q[1] - pos[1]
                    return -0.3 < x * ux + y * uy < 5.0 and abs(x * uy - y * ux) < 1.1
                if not any(in_way(q) for q in hard):
                    self.run_for(seconds, tick, pos, "%d of the gate's strong ones near and none in the way" % len(hard), 500)
                    return True
        # (on foot in the third structure, with a few rounds left: a run was turned back five times by one
        # squad's guns before volume 64, 3,800 ticks within 6 of one place, and dead after them)
        if goal in RUSH_DRY[RUSH_DRY.index(1098):] and "rush" not in s and s.get("turned_back", {}).get(goal, 0) >= 3 and \
                tick - s.get("rushed", -10000) >= 100 and (s.get("vit_now") or (0, 0, 0, 0))[3] >= 0.6:
            s["turned_back"][goal] = 1
            self.run_for(seconds, tick, pos, "turned back three times before volume %d" % goal, 900)
            return True
        # (a run that is on lasts to 3 farther off, and through a sample without the box: a run began one at
        # 9.8, was sent round something, and at 10.4 it was over)
        reach = RUSH.get(goal, 0.0) + (3.0 if "rush" in s else 0.0)
        there = goal in RUSH and (gb is None and "rush" in s or gb is not None and dxy(pos, centre(gb)) < reach and
                                  -(5.0 if goal in RUSH_DRY[1:] else 1.5) <= local(pos, gb)[2] <=
                                  gb[4][2] + (6.0 if goal in RUSH_DRY[1:] else 1.5))
        if "rush" in s:
            if (there or "rush_for" in s) and tick - s["rush"] <= (
                    s["rush_for"] if not there else 1800 if goal in NO_BACK else 900):
                return True
            self.log("t%d the run is over after %d ticks, at %s" % (tick, tick - s["rush"], self.where(pos)))
            s["rushed"] = tick
            s.pop("rush")
            s.pop("rush_for", None)
            return False
        if there and self.o["take"] and (s.get("take") or self.calm(tick) and self.short() and
                                         self.arms(tick, pos, True)):
            return False                    # (a weapon first: a run ran past volume 21's with 114 rounds)
        if goal in RUSH_DRY and goal != 1065 and "rush" not in s and not self.dry():
            return False                    # (the last volume has nothing behind it to save rounds for)
        if not there or tick - s.get("rushed", -10000) < 100 or \
                (s.get("vit_now") or (0, 0, 0, 0))[3] < (0.0 if goal in NO_BACK else 0.95 if s.get("retreat") else 0.6):
            return False
        self.run_for(seconds, tick, pos, "%.1f from volume %s" % (dxy(pos, centre(gb)), goal))
        return True

    def run_for(self, seconds, tick, pos, why, most=None):
        """A run along the way begins: the fight and the retreat are over; one from a retreat takes the way up at its
        nearest place (a run set off from its cover at the place it had come to before, through a wall)."""
        s = self.s
        anew = most or s.get("retreat")
        s["rush"] = tick
        s.pop("rush_for", None)
        if most:
            s["rush_for"] = most
        self.fight_end(tick, "a run")
        for k in ("pending", "climb", "retreat", "retreat_stood", "retreat_from", "retreat_back", "retreat_path",
                  "return", "return_last", "return_stuck", "return_from") + (("hint_i", "hint_line") if anew else ()):
            s.pop(k, None)
        self.log("%.1f s t%d: %s at %s: a run for it, no fight and no way back" % (
            seconds, tick, why, self.where(pos)))

    def returning(self, tick, pos, fw):
        """After a retreat: forward again along the places it went back by, to where the shield fell, and
        only then the walk, its known way taken up at the nearest place (a run went 14 back
        round two corners, then pushed at its way's next place through the walls and gave the way up). A
        place not reached after two pushes is skipped; at most 900 ticks. True while places are left."""
        s = self.s
        path = s.get("return")
        if path is None:
            return False
        pend = s.get("pending")
        if pend and tick < pend["t0"] + pend["n"] + 5:
            return True
        s.pop("pending", None)
        last = s.get("return_last")
        s["return_stuck"] = s.get("return_stuck", 0) + 1 if last is not None and dxy(pos, last) < 0.2 else 0
        s["return_last"] = pos
        if path and s["return_stuck"] >= 2:
            self.skip_place(path, pos)
            s["return_stuck"] = 0
        while path and (dxy(pos, path[0]) < 0.45 or path[0][2] - pos[2] > 1.0):
            path.pop(0)
        if not path or tick - s.get("return_from", tick) > 900:
            for k in ("return", "return_last", "return_stuck", "return_from", "hint_i"):
                s.pop(k, None)
            s.pop("fetching", None)
            self.log("t%d forward again to %s: the walk goes on" % (tick, self.where(pos)))
            return False
        d = dxy(pos, path[0])
        self.push(pos, fw, path[0], max(4, min(60, int(d / SPEED) + 3)), tick, "away")
        return True

    @staticmethod
    def skip_place(path, pos):
        """A place not reached is taken off the path; where it is up a stair or a walk the unit has come off
        (0.3 or more over it), so are the path's others up there (a run pushed at five places of the
        stair to volume 17 in turn from the floor beside it, 100 ticks each, its shield full again)."""
        up = path.pop(0)[2] - pos[2] > 0.3
        if up:
            path[:] = [q for q in path if q[2] - pos[2] <= 0.3]

    def retreat_step(self, tick, pos, fw):
        """The next push of a retreat along its path of trail places: True while places are left."""
        s = self.s
        path = s.get("retreat_path") or []
        last = s.get("retreat_last")
        s["retreat_stuck"] = s.get("retreat_stuck", 0) + 1 if last is not None and dxy(pos, last) < 0.2 else 0
        s["retreat_last"] = pos
        if path and s["retreat_stuck"] >= 2:
            # (two pushes that moved nothing: that place is not reached from here; the next one)
            self.log("t%d the retreat's place %s not reached from %s: skipped" % (
                tick, self.where(path[0]), self.where(pos)))
            self.skip_place(path, pos)
            s["retreat_stuck"] = 0
        # (nor is one more than 1.0 above the unit, which fell off a ledge since: a run pushed at
        # five such places for 600 ticks with its shield full again). A known cover's way may lead up a ramp
        while path and (dxy(pos, path[0]) < 0.45 or path[0][2] - pos[2] > 1.0 and not s.get("retreat_cover")):
            path.pop(0)
        if not path:
            s.pop("retreat_last", None)
            return False
        d = dxy(pos, path[0])
        self.push(pos, fw, path[0], max(4, min(60, int(d / SPEED) + 3)), tick, "away")
        return True

    def threads(self, tick, scripts, pos):
        """The script threads watched: what each evaluates, when it changes."""
        s = self.s
        try:
            ths = scripts[1] if scripts else None
            if not ths or s.get("later"):           # (later.py tells of its levels' scripts itself)
                return
            seen = s.setdefault("threads", {})
            for th in ths:
                if s.get("fifth") or s.get("sixth") or th[2] in (WATCHED_SCRIPTS4 if s.get("fourth") else WATCHED_SCRIPTS):
                    what = ",".join("%s%s" % (fr[0][0], fr[1] if len(fr) > 1 else "") for fr in th[5][:4])
                    if seen.get(th[2]) != what:
                        seen[th[2]] = what
                        self.log("t%d script %d now in %s at %s" % (tick, th[2], what, self.where(pos)))
            alive = set(th[2] for th in ths)
            for n in list(seen):
                if n not in alive:
                    del seen[n]
                    self.log("t%d script %d has ended" % (tick, n))
        except (TypeError, IndexError, KeyError):
            pass

    def extras(self, seconds, tick, reads, pos):
        """The unit's vitality, the script globals, the structure, the cutscene flags and the switch
        records: what changed since the last sample, to the log; the globals and the shield kept."""
        s = self.s
        seen = s.setdefault("ex", {})
        vit = f4(reads.get(VITALITY))
        s["vit_now"] = vit
        if vit and (seen.get("vit") is None or abs(vit[2] - seen["vit"][2]) > 0.005 or
                    abs(vit[3] - seen["vit"][3]) > 0.02):
            self.log("%.1f s t%d: body %.2f of %.2f, shield %.2f of %.2f at %s" % (
                seconds, tick, vit[2], vit[0], vit[3], vit[1], self.where(pos)))
            seen["vit"] = vit
        now = {"structure": reads.get(STRUCTURE), "flags": reads.get("g_scenario->0x1e0")}
        for n in GLOBALS:
            v = reads.get(global_spec(n))
            now["g%d" % n] = v & 0xff if isinstance(v, int) else None     # a boolean: its low byte
        for k in sorted(now):
            if now[k] != seen.get(k):
                self.log("%.1f s t%d: %s reads %s (was %s) at %s" % (seconds, tick, k, now[k], seen.get(k),
                                                                    self.where(pos)))
                seen[k] = now[k]
        for n in sorted(FLAGS):
            v = f3(reads.get(FLAGS[n]))
            if v and seen.get("flag%d" % n) != v:
                seen["flag%d" % n] = v
                self.log("t%d: cutscene flag %d at %s, %.2f from the unit" % (
                    tick, n, self.where(v), math.dist(v, pos)))
        for n in DEVICES_WATCHED:
            sp = device_specs(n)
            place = f3(reads.get(sp[1]))
            vals = [reads.get(sp[2]), reads.get(sp[3])]
            vals = [struct.unpack("<f", v)[0] if isinstance(v, (bytes, bytearray)) and len(v) == 4 else
                    v if isinstance(v, float) else None for v in vals]
            vals = [None if v is None or math.isnan(v) else v for v in vals]    # (as one of the seventh level's reads, each sample)
            if place and (seen.get("dp%d" % n) is None or math.dist(place, seen["dp%d" % n]) > 0.3):
                seen["dp%d" % n] = place
                self.log("t%d: device %d at %s, %.2f from the unit" % (tick, n, self.where(place),
                                                                     math.dist(place, pos)))
            s.setdefault("dev", {})[n] = vals[1] if place else None
            key = tuple(None if v is None else round(v, 1) for v in vals)
            if place and seen.get("dv%d" % n) != key:
                seen["dv%d" % n] = key
                self.log("t%d: device %d position %s power %s" % (tick, n, *("-" if v is None else "%.2f" % v
                                                                               for v in vals)))
        n = reads.get(SWITCHES)
        if isinstance(n, int) and 0 < n < 64 and seen.get("switches") != n:
            seen["switches"] = n
            for i in range(min(n, SWITCH_RECORDS)):
                r = reads.get(switch_spec(i))
                if isinstance(r, int):
                    vol, src, dst = r & 0xffff, (r >> 16) & 0xffff, (r >> 32) & 0xffff
                    self.log("structure switch record %d of %d: trigger volume %d, in structure %d, to structure %d"
                             % (i, n, vol, src, dst))
        was21 = s.get("g21")
        s["g21"], s["g37"], s["g19"] = now["g21"], now["g37"], now["g19"]
        s["g24"], s["g36"] = now["g24"], now["g36"]
        s["globals"] = dict((n, now["g%d" % n]) for n in GLOBALS)
        if s["g21"] and not was21:
            s["g21_at"] = tick
        elif not s["g21"]:
            s.pop("g21_at", None)


# ---- beside a run: port/link.py's --sample-module loads this file once and calls
# sample(view) after each sample; its words are the followed script, the log, the held lines and options

WORDS = ("--script", "--log", "--held", "--opt")
# the runtime's line for a gamepad step it has made (port/runtime/gamepad_script.c): its script line
MADE_RE = re.compile(r"gamepad script: ([0-9.]+) s \(line (\d+)")


def split_words(words):
    """The words link.py hands on, as {"--script": path, "--log": path, "--held": path or None, "--opt":
    [NAME=VALUE...]}: each takes the next word; --opt may come again."""
    own, i = {"--held": None, "--opt": []}, 0
    while i < len(words):
        if words[i] not in WORDS or i + 1 >= len(words):
            raise ValueError("drive.py: not a word of its own with a value: %r" % words[i])
        if words[i] == "--opt":
            own["--opt"].append(words[i + 1])
        else:
            own[words[i]] = words[i + 1]
        i += 2
    for name in ("--script", "--log"):
        if name not in own:
            raise ValueError("drive.py: %s is needed" % name)
    return own


def quick_chains(sampler):
    """link.py's sampler works out every thread's call chain while the run stands still for a sample; with the
    graphics driver's 65 idle threads that is 0.06 s of work, 0.2 to 0.4 s on a busy machine, twice a second
    (runs stood 40 per cent of their time). Only the first thread's (the game's own) is worked out
    from here on. True when the sampler was one to change."""
    code = getattr(sampler, "code", None)
    whole = getattr(code, "call_chain", None)
    if whole is None or getattr(whole, "first_only", False):
        return False
    last = [None]

    def call_chain(sp, pc, data, read_mem):
        # (each sample reads memory through a function of its own, so a new one is a new sample)
        if last[0] is read_mem:
            return []
        last[0] = read_mem
        return whole(sp, pc, data, read_mem)
    call_chain.first_only = True
    code.call_chain = call_chain
    return True


class Beside:
    """The driver beside a run: made at the first sample, made again (with the old one's state) when this
    file changes."""

    def __init__(self, own, path):
        self.own, self.path = own, path
        self.log = open(own["--log"], "a", buffering=1)
        self.mtime, self.driver, self.made, self.failures = None, None, None, 0
        self.wanted = None        # the watches of a file loaded again, to add to the run's
        self.held, self.lines = [], None
        if own["--held"] and os.path.exists(own["--held"]):
            with open(own["--held"]) as f:
                self.held = f.read().split("\n")[:-1]

    def send(self, lines):
        """Appends the lines to the run's script; the number of the last one."""
        if self.lines is None:
            self.lines = self.script().count("\n")
        with open(self.own["--script"], "a") as f:
            f.write("".join(l + "\n" for l in lines))
        self.lines += len(lines)
        return self.lines

    def script(self):
        try:
            with open(self.own["--script"]) as f:
                return f.read()
        except OSError:
            return ""

    def get(self):
        try:
            mtime = [os.stat(p).st_mtime for p in (self.path, later.__file__, second.__file__)]
        except OSError:
            return self.driver
        if mtime != self.mtime:
            self.mtime = mtime
            try:
                for name in ("later", "second"):        # (loaded afresh with it)
                    sys.modules.pop(name, None)
                spec = importlib.util.spec_from_file_location("play_drive", self.path)
                mod = importlib.util.module_from_spec(spec)
                spec.loader.exec_module(mod)
                new = mod.Driver(self.send, self.script, self.log.write,
                                 self.driver.held if self.driver else self.held, mod.parse_opts(self.own["--opt"]))
                if self.driver is not None:
                    new.s, new.sent = self.driver.s, self.driver.sent
                    other = getattr(self.driver, "other", None)
                    if other is not None:       # (and the second player's trail)
                        now = new.beside_me()
                        now.__dict__.update((k, v) for k, v in vars(other).items() if k in vars(now) and k not in ("send", "log"))
                self.log.write("beside: drive.py %s\n" % ("loaded again" if self.driver else "loaded"))
                self.wanted = tuple(mod.WATCHES) if self.driver else None
                self.driver = new
            except Exception:
                self.log.write("beside: drive.py did not load:\n" + traceback.format_exc())
        return self.driver

    def grow(self, view):
        """A file loaded again may watch places the run did not begin with: they are added to the run's watch
        list where link.py can (view.watch(SPEC, ...), which passes over what is watched
        already and returns the ones that cannot be read). With an older link.py they stay unread."""
        wanted, self.wanted = self.wanted, None
        if not wanted or not hasattr(view, "watch"):
            return
        unread = view.watch(*wanted) or ()
        self.log.write("beside: the run's watches are now this file's %d; not to be read: %d\n" % (
            len(wanted), len(unread)))

    def sample(self, view):
        # the runtime's line for each gamepad step it makes names the script's line, so the driver knows how
        # far the followed script has been made
        steps = []
        for line in view.errors:
            m = MADE_RE.search(line)
            if m:
                self.made = max(self.made or 0, int(m.group(2)))
                steps.append((int(m.group(2)), float(m.group(1))))
        try:
            driver = self.get()
            if driver is not None and self.wanted is None:
                self.wanted = driver.s.pop("watch_more", None)      # (a later level's own globals and devices)
            self.grow(view)
            if driver is None or not view.reads:
                return
            driver.made_line = self.made
            driver.steps_made(view.seconds, steps)
            driver.folder = os.path.dirname(self.own["--log"])
            driver.sampler = getattr(view, "sampler", None)
            driver.pid = getattr(view, "pid", None)
            driver.sample(view.seconds, view.scripts[0] if view.scripts else None, view.reads, view.scripts)
        except Exception:
            # the first five failures whole, then one in a hundred (a run goes on whatever the driver does)
            self.failures += 1
            if self.failures <= 5 or self.failures % 100 == 0:
                self.log.write("beside: the driver failed at %.1f s (%d so far):\n%s" % (
                    view.seconds, self.failures, traceback.format_exc()))


BESIDE = []


def begin(view):
    """link.py's call as the run starts: the words read, the log opened."""
    del BESIDE[:]
    BESIDE.append(Beside(split_words(view.words), os.path.abspath(__file__)))
    if quick_chains(getattr(view, "sampler", None)):
        BESIDE[0].log.write("beside: only the game's own thread's call chain is worked out at each sample\n")


def sample(view):
    """link.py's call after each sample."""
    BESIDE[0].sample(view)


def end(view):
    """link.py's call once the run has ended."""
    if BESIDE:
        BESIDE[0].log.close()
