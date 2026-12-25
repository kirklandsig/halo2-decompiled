"""port/menus/settings.py: what a player's settings do once a level runs.

A script of port/menus/scripts whose step in a level carries {probe NAME} in
its comment is measured there: before that step the runner plays the gamepad
by itself for a few seconds (the sticks one axis at a time, a look up and a
walk, the buttons one at a time, the trigger) and reads from the running game what
came of it. The readings are held to what the game's own code makes of the
signed-in profile, so a setting that is kept but does nothing shows as WRONG:

    look speed      player_slot_apply_gamepad_settings's two tables of ten speeds (degrees a second),
                    and the angle the view really turns in a second at its fastest
    look inversion  the sign of the view's pitch as the stick goes up (input_apply_layouts)
    stick layout    which of moving and looking each stick axis drives (input_apply_layouts)
    button layout   which of the game's sixteen actions each button is (player_slot_apply_gamepad_settings)
    auto level      whether the pitch goes back while the player walks, and the
                    game's own flag for it (player_control_build_action)
    vibration       the motor speeds the game asks for while it fires (input_set_gamepad_rumble)
    voice           the voice output kept for the port (voice_set_port_state)
    subtitles       what cutscene_subtitles_are_wanted answers for the profile
    looks           the player's own model, colours and emblem in the level
    variant         the running game's variant against the session's, byte for byte

A game variant is measured in three steps, each a reading and no more:
{variant begins NAME} is the variant the settings' editing screen has as it
opens, {variant kept NAME} the same as it is saved (every setting its game
type offers must have changed), and {variant plays NAME} the variant of the
running game, which must be the kept one, value for value, in this run or in
a later one on the same saves. {variant places NAME} watches the places a map
has for vehicles and weapon stations: what stands at each must be what the
running variant's setting for that kind of place asks
(c_engine_equipment::choose and the choosers it calls), and an empty one's
wait for the next must be as long as its setting makes it
(game_engine_update_map_items).

The game knows values that no menu offers. {variant puts SETTING-VALUE} (the
setting's number in hexadecimal) is the one step here that writes: it puts the
value into the variant under edit, right before the press that has the game
save it, and reads it back.

Only numbers are read and kept. Python 3, standard library only.
"""

import json
import math
import os
import re
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
PROBE_RE = re.compile(r"\{(?:probe ([a-z0-9-]+)|(variant (?:begins|kept|plays|places|puts) [a-z0-9-]+(?: [0-9a-f]+-[0-9a-f]+)*|"
                      r"game (?:ends|holds|near|places) [a-z0-9-]+|game (?:dies|kills|spares|hits|fires|runs|takes|stands|drives|boards|drops|returns|strikes|spites|scores|primes|arms|extends|marks|round) \d+|page [1-6]|"
                      r"session \d+(?: host| guest)?|film (?:comes|(?:ends|stays) [a-z0-9-]+)|program stops|campaign [a-z]+(?: [0-3])?))\}")
TICKLESS = ("variant ", "page ", "game ends", "game places", "game near over", "session ", "film ")   # what is read with no level running, too
KEPT_FILE = "settings.json"  # in a folder of kept saves: the profile as the last run left it
PROBE_MOST = 600.0          # seconds a measurement may take before the step is made without it
WALK_MOST = 900.0           # and one that takes something across a map nobody of the run has walked yet
VIEWS_LEAST = 12            # new views a sweep of the look or the turn needs for a speed (15 to 90 on a machine that keeps up)
SWEEPS_MOST = 3             # times a sweep is made for them

SLOTS, PREFERENCES = "g_player_slots", "g_input_gamepad_globals"
CONTROL, INPUT, PLAYERS = "g_player_control_globals", "g_input_globals", "g_player_records"
OBJECTS, OPTIONS, VOICE, VOICE_ENGINE = "g_object_headers", "g_current_game", "g_voice_globals", "g_voice_xhv"
LANGUAGE, MAP_GLOBALS, SCENARIO = "g_game_language", "g_globals_tag", "g_scenario"
TAGS, ENGINE = "g_tag_instances", "g_multiplayer_match_state"
MANAGER, EDITED_AT = "g_window_manager", 0xf08                 # the window manager's variant under edit
NAMES = (MANAGER, SLOTS, PREFERENCES, CONTROL, INPUT, PLAYERS, OBJECTS, OPTIONS, VOICE, VOICE_ENGINE, LANGUAGE,
         MAP_GLOBALS, SCENARIO, TAGS, ENGINE)

# a player slot (s_player_slot_view) and the profile in it (s_player_profile_settings), offsets in the slot
SLOT_SIZE, PROFILE, PROFILE_SIZE = 0xc70, 0x18, 0x1e0
FLAGS_AT, BUTTONS_AT, STICKS_AT, SPEED_AT = 0xfc, 0x100, 0x101, 0x102
LOOKS_AT, LOOKS_SIZE = 0x118, 8                         # four colours, model, two emblem parts, emblem flag
MASK_AT, OUTPUT_AT, OFFLINE_AT, SUBTITLES_AT = 0x148, 0x14c, 0x150, 0x151
# the gamepad preferences (s_gamepad_preferences) and the mapped input after the four of them (s_mapped_gamepad_state)
PREFERENCES_SIZE, MAPPED, MAPPED_SIZE = 0x1c, 0x70, 0x50
# the player control globals (s_player_control_globals_view): an entry a local player
CONTROL_FIRST, CONTROL_SIZE = 0x14, 0x94
CONTROL_UNIT, CONTROL_ANGLES, CONTROL_LEVELS = 0x0, 0x10, 0x30
RUMBLE_AT = 0x19c                                       # s_input_globals::rumble, two words a gamepad
POOL_DATA, PLAYER_LOOKS = 0x44, 0x84
PLAYER_SIZE, PLAYER_UNIT, PLAYERS_MOST = 0x21c, 0x2c, 16    # s_player_datum
PADS = 4
STILL_VIEW, STILL_WALK = 0.5, 0.05                      # degrees between two looks, and a part of the stick's way
POOL_COUNT, HEADER_SIZE = 0x20, 0xc                     # the objects' pool: its places and an object's header
KINDS = {1: "vehicles", 2: "weapons", 3: "equipment"}   # the objects a variant's settings choose
UNIT_LIFE, UNIT_WEAPONS, UNIT_GRENADES = 0xec, 0x218, 0x23e     # body and shield; four weapons; two kinds of grenade
VOICE_PORTS, VOICE_READY = 0x130, 0x140
VARIANT_AT, VARIANT_SIZE = 0x13c, 0x130                 # the variant in the game options
SESSION_VARIANT = 0x4db0
MAP_LANGUAGE = 0xac
# the map's places for what comes back in a game (the scenario's, 0x90 bytes
# each), the engine's state of each (s_netgame_entry_state: the object, the
# seconds until the next, the seconds it was left alone) and the multiplayer
# globals' vehicles and weapon stations (c_engine_equipment::choose)
PLACES, PLACE_SIZE, STATES_AT, STATE_SIZE = 0x120, 0x90, 0x7dc, 8
PLACE_SECONDS, PLACE_KIND, PLACE_GROUP, PLACE_TAG = 0xe, 0x14, 0x58, 0x5c
RULES_TAG, RULES_DATA, RULES_OBJECTS = 0x16c, 0xc, 0x74
RESPAWN_AT, CHOICES_AT = 0xcc, 0xcd                     # in the variant: setting 0x4b, and 0x4c and on by kind of place
PLACES_MOST = 100                                       # the engine's places
# the longest watch of them in seconds; and as long as a watch for waits no longer than that may take, on a machine
# where the game runs slower than the clock (a measurement has PROBE_MOST)
PLACES_WATCH, PLACES_SLOW = 150.0, 220.0
CAME_SLACK = 3.0                                        # how far from its time a wait may run out: the count is in whole seconds
# what each value of a kind's setting puts there, by its place in that list:
# a number, NOTHING, or ANY of those before it; a value not named leaves the map's own
NOTHING, ANY = "nothing", "any"
_LIGHT, _HEAVY = {1: 0, 2: 0, 3: 1, 4: 6, 5: 5, 6: ANY, 7: NOTHING}, {1: 2, 2: 3, 3: ANY, 4: NOTHING}
_STATION = {1: 7, 2: 9, 3: 8, 4: 10, 5: ANY, 6: NOTHING}
CHOICES = {1: _LIGHT, 2: _LIGHT, 3: _HEAVY, 4: {1: 4, 2: 4, 3: ANY, 4: NOTHING}, 5: _HEAVY, 6: _STATION, 7: _STATION}
# the look control of the map's globals (player_control_read_gamepad): the stick's curve
# (its places and where they are) and, across and up, how long a turn at full
# stick is held until it is at its fastest, and how much faster it is then
MAP_LOOK, LOOK_CURVE, LOOK_HOLDS = 0xf4, 0x74, (0x4c, 0x54)

# player_slot_apply_gamepad_settings: the ten speeds, degrees a second
SPEEDS_ACROSS = tuple(80.0 + 20.0 * i for i in range(10))
SPEEDS_UP = tuple(40.0 + 10.0 * i for i in range(10))
# input_preferences_set_defaults: the button each of the sixteen actions reads, and what the layouts change
ACTIONS = (0, 4, 2, 3, 1, 5, 6, 7, 12, 13, 14, 15, 10, 11, 0, 1)
LAYOUTS = ({}, {6: 7, 7: 6}, {4: 6, 6: 1}, {4: 15, 11: 1})
# the buttons in the order of a gamepad state's values: eight analog ones, then the digital ones
BUTTONS = ("a-button", "b-button", "x-button", "y-button", "black-button", "white-button", "left-trigger",
           "right-trigger", "dpad-up", "dpad-down", "dpad-left", "dpad-right", "start-button", "back-button",
           "left-thumb", "right-thumb")
TRIED = BUTTONS[:8] + BUTTONS[14:]
FIRE = 7                                                # the action that fires the weapon
# input_apply_layouts's switch: what (left x, left y, right x, right y) drive for each stick layout
AXES = (("side", "ahead", "turn", "look"), ("turn", "look", "side", "ahead"),
        ("turn", "ahead", "side", "look"), ("side", "look", "turn", "ahead"))
AXIS_STEPS = (("left", 1, 0), ("left", 0, 1), ("right", 1, 0), ("right", 0, 1))
# game_variant_set_setting's table: where each setting a menu offers is in the variant:
# "bit" (of a long), "long", "word" or "byte". A type's own settings share
# the words from +0xf0, so a setting is looked at for its own type only
FIELDS = dict([(i, ("long", 0x50)) for i in range(1, 10)] + [(0x4b + i, ("byte", 0xcc + i)) for i in range(9)] + [
    (0x0, ("long", 0x4c)), (0xa, ("long", 0x54)), (0x5a, ("long", 0x78)), (0x10, ("long", 0x7c)),
    (0x11, ("long", 0x80)), (0x12, ("long", 0x84)), (0x13, ("long", 0x88)), (0x17, ("long", 0xa4)),
    (0x19, ("long", 0xa8)), (0x1a, ("long", 0xac)), (0x57, ("byte", 0xd5)), (0x59, ("byte", 0xd6)),
    (0x5e, ("byte", 0xd7)), (0x4a, ("word", 0xf0)), (0x62, ("word", 0xf2)), (0x2c, ("word", 0xf6)),
    (0x2d, ("word", 0xf8)), (0x2f, ("word", 0xfa)), (0x3f, ("word", 0x108))] +
    [(i, ("word", 0xf4)) for i in (0x28, 0x2b, 0x60, 0x63)] + [(i, ("long", 0xf4)) for i in (0x36, 0x3d)] +
    [(i, ("long", 0xf8)) for i in (0x37, 0x40)] + [(i, ("long", 0xfc)) for i in (0x38, 0x41)] +
    [(i, ("long", 0x100)) for i in (0x3a, 0x43)] + [(i, ("long", 0x104)) for i in (0x32, 0x3b)])
FIELDS.update((i, ("bit", 0x48, bit)) for i, bit in (
    (0xb, 3), (0xc, 4), (0x14, 1), (0x15, 2), (0x16, 6), (0x18, 7), (0x54, 8), (0x55, 9), (0x56, 10), (0x58, 11),
    (0x68, 12), (0x69, 13), (0x6f, 14), (0x5b, 0)))
FIELDS.update((i, ("bit", 0xf0, bit)) for bit, those in enumerate((
    (0x1c, 0x26, 0x2e, 0x49), (0x1d, 0x27, 0x33, 0x3c, 0x47, 0x64), (0x1e, 0x29, 0x34, 0x48, 0x5c, 0x66),
    (0x2a, 0x35, 0x3e, 0x44, 0x67), (0x39, 0x42, 0x45, 0x65), (0x46, 0x61), (0x6a, 0x6c, 0x6d), (0x6b, 0x6e)))
    for i in those)
# the settings every type offers (SHARED: on three pages that are the same for
# each, the players, the vehicles, and the weapons and equipment), and each
# type's (by its engine) own: its score, its team settings and its own page
SHARED = (0x5a, 0x10, 0x11, 0x12, 0x13, 0x14, 0x15, 0x68, 0x69, 0x4b, 0x4c, 0x4d, 0x4e, 0x4f, 0x51, 0x52, 0x59, 0x5e,
          0x58, 0x53, 0x57, 0x56, 0x54, 0x55)
EVERY = SHARED + (0x0, 0xa, 0xb, 0xc, 0x18, 0x19, 0x1a)
OFFERED = {2: (0x2, 0x1c, 0x1d, 0x1e, 0x5b, 0x17, 0x16, 0x6f),
           1: (0x1, 0x32, 0x33, 0x35, 0x34, 0x36, 0x37, 0x38, 0x6a, 0x6b, 0x39, 0x3a, 0x16, 0x6f),
           3: (0x3, 0x2b, 0x2c, 0x2d, 0x66, 0x64, 0x2e, 0x2f, 0x5b, 0x17, 0x16, 0x6f),
           4: (0x4, 0x26, 0x28, 0x27, 0x29, 0x2a, 0x65, 0x5b, 0x17, 0x16, 0x6f),
           7: (0x7, 0x44, 0x45, 0x46, 0x47, 0x48, 0x49, 0x60, 0x6c),
           8: (0x8, 0x4a, 0x62, 0x63, 0x16, 0x6f),
           9: (0x9, 0x3b, 0x43, 0x3c, 0x5c, 0x3d, 0x3f, 0x61, 0x40, 0x41, 0x6d, 0x6e, 0x42, 0x16, 0x6f)}
ENGINE_AT = 0x44
TICKS = 30.0                                            # the game's ticks a second


def probe_name(note):
    """The measurement a step's comment asks for, or None."""
    m = PROBE_RE.search(note or "")
    return m.group(1) or m.group(2) if m else None


def finished(got):
    """Whether a measurement was read to its end."""
    return "motors" in got or "bytes" in got or "said" in got


def block(mem, at, size):
    """SIZE bytes of the game at AT, or None."""
    if not at:
        return None
    try:
        mem.seek(at)
        raw = mem.read(size)
    except (OSError, ValueError, OverflowError):
        return None
    return raw if len(raw) == size else None


def word(mem, at):
    raw = block(mem, at, 4)
    return struct.unpack("<I", raw)[0] if raw else None


def read_profile(raw):
    """A profile's settings from its bytes (PROFILE_SIZE of them)."""
    flags, = struct.unpack_from("<I", raw, FLAGS_AT)
    mask, output = struct.unpack_from("<ii", raw, MASK_AT)
    return {"inverted": bool(flags & 1), "vibration off": bool(flags & 2), "flight inverted": bool(flags & 4),
            "auto level": bool(flags & 8), "buttons": raw[BUTTONS_AT], "sticks": raw[STICKS_AT],
            "speed": raw[SPEED_AT], "looks": list(raw[LOOKS_AT:LOOKS_AT + LOOKS_SIZE]), "voice mask": mask,
            "voice output": output, "appear offline": bool(raw[OFFLINE_AT]), "subtitles": raw[SUBTITLES_AT]}


def wanted_preferences(profile):
    """The gamepad preferences player_slot_apply_gamepad_settings makes of a profile."""
    row = min(max(profile["speed"], 1), 10) - 1
    actions = list(ACTIONS)
    for action, button in LAYOUTS[profile["buttons"] if profile["buttons"] < 4 else 0].items():
        actions[action] = button
    return {"across": SPEEDS_ACROSS[row], "up": SPEEDS_UP[row], "actions": actions,
            "sticks": min(profile["sticks"], 3), "inverted": profile["inverted"]}


def read_preferences(raw):
    across, up = struct.unpack_from("<ff", raw, 0)
    sticks, inverted = struct.unpack_from("<hB", raw, 0x18)
    return {"across": across, "up": up, "actions": list(raw[8:24]), "sticks": sticks, "inverted": bool(inverted)}


def variant_values(raw):
    """Each setting a variant's type offers and its value, from its bytes."""
    out = {}
    for setting in EVERY + OFFERED.get(struct.unpack_from("<i", raw, ENGINE_AT)[0], ()):
        kind, at = FIELDS[setting][:2]
        value, = struct.unpack_from({"bit": "<I", "long": "<i", "word": "<h", "byte": "<B"}[kind], raw, at)
        out[setting] = value >> FIELDS[setting][2] & 1 if kind == "bit" else value
    return out


def turned(before, after):
    """The angle from BEFORE to AFTER in degrees, the short way round."""
    return math.degrees((after - before + math.pi) % (2 * math.pi) - math.pi)


def speed(path, which, likely):
    """How fast one angle of PATH's samples (second, yaw, pitch), one for each
    new view, went at the end of its way, in degrees a second: over the last
    half of the way it went, and not the last tenth, where the pitch comes to
    its limit. The seconds are real ones: the game turns the view by a frame's
    real time, however few ticks it runs for it (main_loop_run_frame's loop; two
    at most in a split screen game). A slow frame can turn it by half a circle
    or more: of the angles that end there, the one nearest to the LIKELY speed
    counts (0: the angle never goes round), each way round tried in turn."""
    ways = []
    for side in (1, -1):
        way, off = [0.0], 0.0
        for a, b in zip(path, path[1:]):
            step, wanted = turned(a[which], b[which]), side * likely * (b[0] - a[0])
            if likely and step:
                step = min((step + 360 * k for k in range(-4, 5)), key=lambda angle: abs(angle - wanted))
                off += abs(step - wanted)
            way.append(way[-1] + step)
        ways.append((off, way))
    way = min(ways)[1]
    whole = max(way, key=abs)
    if abs(whole) < 3:
        return 0.0
    part = [(p[0], w) for p, w in zip(path, way) if 0.5 <= w / whole <= 0.9]
    if len(part) < 2:
        part = [(p[0], w) for p, w in zip(path, way)]
    return (part[-1][1] - part[0][1]) / max(part[-1][0] - part[0][0], 0.01)


class Probe:
    """One run's measurements. The step driver asks done(NAME) when the step
    that carries it could be made; from then on look() is called at every look
    of the runner until the measurement is over. ADD appends one line to the
    script the game follows, ADDRESS gives a global's place and SESSION the
    session's in the memory given; PUT writes bytes at an address, MEMBERS
    says who is in the session (games.session), SHARED is what the copies of
    one game tell each other, FRONT gives the screen on top and its row
    with the focus, and CLOCK the level's tick at the moment it is asked."""

    def __init__(self, add, address, session, pad=0, put=None, page=None, members=None, shared=None, front=None,
                 clock=None):
        self.front, self.clock = front, clock or (lambda: self.tick)
        self.add, self.address, self.session, self.pad, self.put = add, address, session, pad, put
        self.members, self.shared = members, {} if shared is None else shared
        self.page, self.rules, self.kept = page, games.Rules(address), {}
        self.name = self.steps = self.wait = None
        self.addresses, self.results, self.finished = {}, [], set()
        self.mem = self.tick = None
        self.now = 0.0
        self.others = None      # while a measurement plays: {another player's gamepad: its control as last read}
        self.stirred, self.beside = set(), set()

    @property
    def active(self):
        return self.steps is not None

    def done(self, name, pad=0):
        if name in self.finished:
            return True
        if self.steps is None:
            self.name, self.wait, self.pad = name, None, pad
            self.steps = self.read_variant() if name.startswith("variant ") else \
                games.steps(self, name) if " " in name else self.measure()
        return False

    def leave(self, name):
        """The step that asked for NAME was made: a later step that asks for
        the same is measured anew, and one not over by now is given up."""
        self.finished.discard(name)
        if self.steps is not None and self.name == name:
            self.steps = self.wait = self.others = None

    def look(self, mem, tick, now):
        """One look: goes on with the measurement when what it waits for came."""
        self.mem, self.tick, self.now = mem, tick, now
        if self.others is not None:
            self.watch_others()
        if self.steps is None or (tick is None and not self.name.startswith(TICKLESS)) or (
                self.wait is not None and not self.wait()):
            return      # (between two levels there is no tick, and no wait is over)
        try:
            self.wait = next(self.steps)
        except StopIteration:
            self.finished.add(self.name)
            self.steps = self.wait = None

    def said(self, verdicts, **more):
        """Ends a measurement of games.py's: its verdicts, as judge gives them."""
        self.results.append(dict(more, name=self.name, tick=self.tick, pad=self.pad + 1, said=[list(v) for v in verdicts]))

    # what the measurement reads

    def at(self, name):
        if name not in self.addresses:
            self.addresses[name] = self.address(name)
        return self.addresses[name]

    def control(self, pad=None):
        """(unit, yaw, pitch, movement ahead and aside, whether the view is
        levelling) of the player at the gamepad measured, or at PAD."""
        base = word(self.mem, self.at(CONTROL))
        raw = block(self.mem, base and base + CONTROL_FIRST + (self.pad if pad is None else pad) * CONTROL_SIZE,
                    CONTROL_SIZE)
        if raw is None:
            return None
        unit, = struct.unpack_from("<i", raw, CONTROL_UNIT)
        yaw, pitch, ahead, side = struct.unpack_from("<ffff", raw, CONTROL_ANGLES)
        return unit, yaw, pitch, ahead, side, bool(raw[CONTROL_LEVELS])

    def quickest(self):
        """How much of its table's speed the view has at full stick, as a turn
        begins and at its fastest: [across, up], each (at first, at most)."""
        world = word(self.mem, self.at(MAP_GLOBALS))
        look = world and word(self.mem, world + MAP_LOOK)
        raw = block(self.mem, look, LOOK_HOLDS[1] + 8)
        curve = block(self.mem, look and look + LOOK_CURVE, 8)
        count, places = struct.unpack("<hxxI", curve) if raw and curve else (0, 0)
        last = block(self.mem, places and count > 0 and places + (count - 1) * 4, 4)
        if last is None:
            return None
        full, = struct.unpack("<f", last)
        return [[full, full * max(struct.unpack_from("<ff", raw, at)[1], 1.0)] for at in LOOK_HOLDS]

    def mapped(self, pad=None):
        return block(self.mem, self.at(PREFERENCES) + MAPPED + (self.pad if pad is None else pad) * MAPPED_SIZE,
                     MAPPED_SIZE)

    def watch_others(self):
        """What the other players at this screen did while this gamepad alone
        was played: a view that turned, a walk, or a button, in self.stirred.
        (A view is held to the one before only while its unit is the same: a
        player who comes back into the game looks where the game puts them.)"""
        for pad in range(PADS):
            now = pad != self.pad and self.control(pad)
            if not now or now[0] == -1:
                self.others.pop(pad, None)
                continue
            self.beside.add(pad)
            before = self.others.get(pad)
            if before and before[0] == now[0] and (abs(turned(before[1], now[1])) > STILL_VIEW or
                                                   abs(turned(before[2], now[2])) > STILL_VIEW and not now[5]):
                self.stirred.add("%d's view" % (pad + 1))
            if abs(now[3]) > STILL_WALK or abs(now[4]) > STILL_WALK:
                self.stirred.add("%d's walk" % (pad + 1))
            raw = self.mapped(pad)
            if raw and any(raw[:16]):
                self.stirred.add("%d's buttons" % (pad + 1))
            self.others[pad] = now

    def rumble(self):
        raw = block(self.mem, self.at(INPUT) + RUMBLE_AT + self.pad * 4, 4)
        return max(struct.unpack("<HH", raw)) if raw else 0

    # what the measurement waits for

    def ticks(self, count, each=None):
        """A wait of COUNT game ticks; EACH is called at every look of it."""
        start = self.tick

        def over():
            if each:
                each()
            return self.tick is not None and (start is None or self.tick < start or self.tick - start >= count)
        return over

    def seconds(self, count, each):
        """The same for COUNT real seconds, what a view's turn goes by."""
        start = self.now

        def over():
            each()
            return self.now - start >= count
        return over

    def until(self, come, most):
        """A wait for COME, for no more than MOST ticks."""
        late = self.ticks(most)
        return lambda: come() or late()

    def pitch(self):
        """How far up the view looks, in degrees."""
        return turned(0.0, (self.control() or (0, 0.0, 0.0))[2])

    def aim(self, look, pitch):
        """Brings the view to PITCH degrees with the LOOK's stick (its name,
        and which way of it is up), gently: a tick's step stays small."""
        side = 1 if pitch > self.pitch() else -1
        if abs(self.pitch() - pitch) > 4:
            self.pad_line("stick %s 0 %g" % (look[0], 0.5 * side * look[1]))
            yield self.until(lambda: (self.pitch() - pitch) * side >= 0, 150)
            self.pad_line("stick %s 0 0" % look[0])
            yield self.ticks(6)

    def pad_line(self, text, pad=None):
        pad = self.pad if pad is None else pad
        self.add("+0 %s%s\n" % ("pad %d " % (pad + 1) if pad else "", text))

    def measure(self):
        """The measurement, a generator: each yield is what it waits for."""
        began, most = self.now, self.now + PROBE_MOST
        yield lambda: (self.control() or (-1,))[0] != -1 or self.now > most
        yield self.ticks(45)
        got = {"name": self.name, "second": None, "tick": self.tick, "pad": self.pad + 1}
        self.results.append(got)
        self.others, self.stirred, self.beside = {}, set(), set()
        slot = self.at(SLOTS) + self.pad * SLOT_SIZE
        profile = read_profile(block(self.mem, slot + PROFILE, PROFILE_SIZE))
        got["profile"] = profile
        got["preferences"] = read_preferences(block(self.mem, self.at(PREFERENCES) + self.pad * PREFERENCES_SIZE,
                                                    PREFERENCES_SIZE))
        got["quickest"] = self.quickest()
        self.read_rest(got, profile)
        wanted = wanted_preferences(profile)
        # each stick axis alone: what it moves, and how fast the view goes
        got["axes"] = []
        names = AXES[wanted["sticks"]]
        likely = wanted["across"] * sum((got["quickest"] or [[1.0, 1.0]])[0]) / 2
        look = AXIS_STEPS[names.index("look")][0], -1 if wanted["inverted"] else 1
        for (stick, x, y), drives in zip(AXIS_STEPS, names):
            sweeps = []
            for _ in range(SWEEPS_MOST):
                # (the whole way up for the look, from below: its sweep is short)
                yield from self.aim(look, -70.0 * look[1] if drives == "look" else 0.0)
                self.pad_line("stick %s %d %d" % (stick, x, y))
                path, moves = [], [0.0, 0.0]

                def sample():
                    control = self.control()
                    if control:
                        moves[:] = control[3:5]
                        if not path or control[1:3] != path[-1][1:]:
                            path.append((self.now,) + control[1:3])
                # (the turn goes on for longer, past its run-up; the look comes to its limit)
                yield self.seconds(3.0 if drives == "turn" else 1.5, sample)
                self.pad_line("stick %s 0 0" % stick)
                sweeps.append((round(speed(path, 1, likely), 1), round(speed(path, 2, 0.0), 1)))
                # (a busy machine may draw too few views for a speed: the sweep is made
                # again, and if none has enough of them the middle one of all counts)
                if drives not in ("turn", "look") or len(path) >= VIEWS_LEAST:
                    sweeps = sweeps[-1:]
                    break
                yield self.ticks(6)
            turn, look_speed = (sorted(way)[len(sweeps) // 2] for way in zip(*sweeps))
            got["axes"].append({"stick": stick, "x": x, "y": y, "views": len(path),
                                "turn": turn, "look": look_speed, "ahead": round(moves[0], 2),
                                "side": round(moves[1], 2)})
            yield self.ticks(6)
        # a look up, then a walk with no hand on the look
        ahead = AXIS_STEPS[names.index("ahead")]
        yield from self.aim(look, 30.0)
        before = self.pitch()
        levelled = []
        self.pad_line("stick %s 0 1" % ahead[0])

        def walked():
            levelled.append((self.control() or [False])[-1])
            return abs(self.pitch()) < abs(before) / 2
        yield self.until(walked, 200)
        self.pad_line("stick %s 0 0" % ahead[0])
        got["walk"] = {"pitch before": round(before, 1), "pitch after": round(self.pitch(), 1),
                       "levelling seen": any(levelled)}
        yield self.ticks(10)
        # each button alone: the actions the game reads it as
        got["buttons"] = {}
        for button in TRIED:
            self.pad_line("down %s" % button)
            pressed = set()

            def held():
                raw = self.mapped()
                if raw:
                    pressed.update(i for i in range(16) if raw[i])
                return pressed
            # (the game reads the gamepad once a frame, and a slow frame is many ticks)
            yield self.until(held, 30)
            yield self.ticks(3, held)
            self.pad_line("up %s" % button)
            got["buttons"][button] = sorted(pressed)
            yield self.until(lambda: not any((self.mapped() or b"")[:16]), 30)
            yield self.ticks(3)
        # (one of them throws a grenade, and a wall near by can send it back: the player has to be there to fire)
        yield self.until(lambda: (self.control() or (-1,))[0] != -1, 600)
        yield self.ticks(20)
        # the weapon fired: the motors
        fire = BUTTONS[wanted["actions"][FIRE]]
        felt = [0]
        self.pad_line("down %s" % fire)
        yield self.ticks(45, lambda: felt.append(self.rumble()))
        self.pad_line("up %s" % fire)
        got["motors"] = max(felt)
        yield self.ticks(20)
        got["took"] = round(self.now - began, 1)
        self.others = None
        got["others"] = {"gamepads": sorted(p + 1 for p in self.beside), "stirred": sorted(self.stirred)}

    def census(self):
        """What the variant's settings put in the level: how many of each
        kind of vehicle, weapon and equipment there are (a kind is its tag's
        number), and what the first player carries."""
        pool = word(self.mem, self.at(OBJECTS))
        count, data = (word(self.mem, pool + POOL_COUNT), word(self.mem, pool + POOL_DATA)) if pool else (None, None)
        raw = block(self.mem, data, count * HEADER_SIZE) if count and count <= 0x1000 else None
        if raw is None:
            return None
        there, kinds = {}, dict((name, {}) for name in KINDS.values())
        for i in range(count):
            _, flags, kind, _, at = struct.unpack_from("<hBBII", raw, i * HEADER_SIZE)
            if at and kind in KINDS:
                tag = word(self.mem, at)
                there[i] = tag & 0xffff if tag is not None else None
                kinds[KINDS[kind]][there[i]] = kinds[KINDS[kind]].get(there[i], 0) + 1
        out = dict((name, sorted([k, n] for k, n in found.items())) for name, found in kinds.items())
        unit = (self.control() or (-1,))[0]
        at = unit != -1 and struct.unpack_from("<I", raw, (unit & 0xffff) * HEADER_SIZE + 8)[0]
        life, held = block(self.mem, at, UNIT_LIFE + 8), block(self.mem, at, UNIT_GRENADES + 2)
        if life and held:
            out["life"] = [round(x, 2) for x in struct.unpack_from("<ff", life, UNIT_LIFE)]
            out["carried"] = [there.get(w & 0xffff) for w in struct.unpack_from("<4i", held, UNIT_WEAPONS) if w != -1]
            out["grenades"] = list(held[UNIT_GRENADES:UNIT_GRENADES + 2])
        return out

    def places(self):
        """The map's places of a vehicle's or a weapon station's kind: [place,
        kind, the seconds the map gives it, the tag of what stands there or
        None, the seconds until the next]."""
        scenario, engine = word(self.mem, self.at(SCENARIO)), word(self.mem, self.at(ENGINE))
        count = min(word(self.mem, scenario and scenario + PLACES) or 0, PLACES_MOST)
        data = word(self.mem, scenario and scenario + PLACES + 4)
        raw = block(self.mem, data, count * PLACE_SIZE) if count else None
        states = block(self.mem, engine and engine + STATES_AT, count * STATE_SIZE) if count else None
        pool = word(self.mem, self.at(OBJECTS))
        objects = word(self.mem, pool and pool + POOL_DATA)
        out = []
        for i in range(count if raw and states and objects else 0):
            seconds, = struct.unpack_from("<h", raw, i * PLACE_SIZE + PLACE_SECONDS)
            kind, = struct.unpack_from("<b", raw, i * PLACE_SIZE + PLACE_KIND)
            group, tag = struct.unpack_from("<4si", raw, i * PLACE_SIZE + PLACE_GROUP)
            if kind not in CHOICES:
                continue
            if not seconds and tag != -1 and group in (b"cmti", b"chev"):   # (a collection of items or of vehicles)
                at = self.tag(tag)
                seconds, = struct.unpack("<h", block(self.mem, at and at + 8, 2) or bytes(2))
            there, wait = struct.unpack_from("<ih", states, i * STATE_SIZE)
            at = there != -1 and word(self.mem, objects + (there & 0xffff) * HEADER_SIZE + 8)
            stands = word(self.mem, at) if at else None
            out.append([i, kind, seconds or 30, stands and stands & 0xffff, wait])
        return out

    def tag(self, index):
        tags = word(self.mem, self.at(TAGS))
        return word(self.mem, tags + (index & 0xffff) * 16 + 8) if tags else None

    def watch_places(self):
        """The places as they are, and for each empty one the longest wait
        seen and the level's tick at which it ran out: something stands there
        then, or, where neither the map nor the variant names a thing for the
        place, the game places nothing and begins the wait again
        (game_engine_create_map_item). The watch lasts as long as the longest wait can be,
        or until every wait has run out. The game begins each place's wait at 1
        (game_engine_restart_map_items) and counts it down only for the places its game type
        uses, so one that stays at 1 is not the game's."""
        options = word(self.mem, self.at(OPTIONS))
        raw = block(self.mem, options and options + VARIANT_AT, VARIANT_SIZE)
        rules = word(self.mem, self.at(MAP_GLOBALS))
        rules = self.tag(word(self.mem, rules + RULES_TAG)) if rules else None
        data = word(self.mem, rules and rules + RULES_DATA)
        listed = block(self.mem, word(self.mem, data and data + RULES_OBJECTS), 12 * 8)
        first = self.places()
        got = {"name": self.name, "tick": self.tick, "what": "places", "level": self.census(), "places": first,
               "bytes": raw[ENGINE_AT:].hex() if raw else "", "respawn": raw[RESPAWN_AT] if raw else 0,
               "choices": list(raw[CHOICES_AT:CHOICES_AT + 7]) if raw else [],
               "objects": [struct.unpack_from("<i", listed, i * 8 + 4)[0] & 0xffff for i in range(12)] if listed else []}
        waits, came, again = dict((p[0], {p[4]}) for p in first if p[3] is None), {}, {}
        last = dict((p[0], p[4]) for p in first)

        def see():
            for place, _, _, stands, wait in self.places():
                if place in waits:
                    waits[place].add(wait if stands is None else 0)
                    if stands is not None:
                        came.setdefault(place, self.tick)
                    elif wait > last[place] >= 0 and max(waits[place] - {wait}) > 1 and place not in came:
                        again.setdefault(place, self.tick)
                    last[place] = wait
        if waits:
            longest = max(max(waited(p[2], got["respawn"]) for p in first if p[0] in waits) * 1.1 + 5, 20.0)
            # the waits go by the game's ticks; one too long to be seen whole is judged by what is left of it
            whole = self.ticks(longest * TICKS) if longest <= PLACES_WATCH else lambda: False
            over = self.seconds(PLACES_SLOW if longest <= PLACES_WATCH else PLACES_WATCH, see)
            yield lambda: over() or whole() or len(came) + len(again) == len(waits)
        got["came"] = sorted([k, v] for k, v in came.items() if v is not None)
        got["again"] = sorted([k, v] for k, v in again.items() if v is not None)
        got["waits"] = sorted([k, max(v)] for k, v in waits.items() if v != {1})
        got["others"] = sorted(k for k, v in waits.items() if v == {1})
        self.results.append(got)

    def read_variant(self):
        """The variant under edit, or the running game's; no hand on the pad."""
        _, what, name = self.name.split()[:3]
        yield lambda: True
        if what == "places":
            yield from self.watch_places()
            return
        if what == "plays":
            options = word(self.mem, self.at(OPTIONS))
            at = options and options + VARIANT_AT
        else:
            at = self.at(MANAGER)
            at = at and at + EDITED_AT
        puts = []
        for pair in self.name.split()[2:] if what == "puts" else []:
            setting, value = (int(x, 16) for x in pair.split("-"))
            size, field = FIELDS[setting][:2]
            field, size = at and at + field, {"byte": 1, "word": 2, "long": 4, "bit": 4}[size]
            before = after = int.from_bytes(block(self.mem, field, size) or b"", "little")
            if len(FIELDS[setting]) > 2:            # (one bit of a word of them)
                bit = 1 << FIELDS[setting][2]
                self.put(field, (before | bit if value else before & ~bit).to_bytes(size, "little"))
                after = int.from_bytes(block(self.mem, field, size) or b"", "little")
                before, after = bool(before & bit), bool(after & bit)
            else:
                self.put(field, value.to_bytes(size, "little"))
                after = int.from_bytes(block(self.mem, field, size) or b"", "little")
            puts.append([setting, value, int(before), int(after)])
        raw = block(self.mem, at, VARIANT_SIZE)
        census = self.census() if what == "plays" else None
        if raw:
            self.results.append({"level": census, "name": self.name, "tick": self.tick, "what": what, "variant": name,
                                 "bytes": raw[ENGINE_AT:].hex()})
            if puts:
                self.results[-1]["puts"] = puts

    def read_rest(self, got, profile):
        """What needs no hand on the gamepad."""
        got["level"] = self.census()
        voice, engine = self.at(VOICE), self.at(VOICE_ENGINE)
        raw = block(self.mem, voice and voice + VOICE_PORTS, 0x14)
        got["voice"] = None if raw is None else {
            "output": struct.unpack_from("<i", raw, self.pad * 4)[0], "ready": bool(raw[VOICE_READY - VOICE_PORTS]),
            "engine": engine is not None}
        language = word(self.mem, self.at(LANGUAGE))
        spoken = 0
        if word(self.mem, self.at(SCENARIO)):
            raw = word(self.mem, (word(self.mem, self.at(MAP_GLOBALS)) or 0) + MAP_LANGUAGE)
            spoken = raw if raw is not None and raw < 9 else 0
        got["subtitles"] = profile["subtitles"] == 1 or (profile["subtitles"] == 0 and language != spoken)
        got["same language"] = language == spoken
        pool = word(self.mem, self.at(PLAYERS))
        data = word(self.mem, pool + POOL_DATA) if pool else None
        unit = (self.control() or (-1,))[0]
        mine = [i for i in range(PLAYERS_MOST) if data and unit != -1 and
                word(self.mem, data + i * PLAYER_SIZE + PLAYER_UNIT) == unit & 0xffffffff]
        raw = block(self.mem, data and data + (mine or [self.pad])[0] * PLAYER_SIZE + PLAYER_LOOKS, LOOKS_SIZE)
        got["looks"] = list(raw) if raw else None
        options = word(self.mem, self.at(OPTIONS))
        raw = block(self.mem, options and options + VARIANT_AT, VARIANT_SIZE)
        got["variant"] = raw.hex() if raw else None
        session = self.session(self.mem)
        kept = block(self.mem, session and session + SESSION_VARIANT, VARIANT_SIZE)
        got["variant as the session's"] = None if raw is None or kept is None else raw[0x44:] == kept[0x44:]


def values_of(text):
    return variant_values(bytes(ENGINE_AT) + bytes.fromhex(text))


def waited(seconds, respawn):
    """The seconds until the next vehicle, of a place whose map gives it
    SECONDS, with setting 0x4b at RESPAWN (game_engine_update_map_items); -1 is never."""
    return {1: -1, 2: seconds >> 1, 3: seconds << 1}.get(respawn, seconds)


def wait_right(asks, seen, tick):
    """Whether SEEN, the longest wait of an empty place, is what a wait of ASKS
    seconds shows (game_engine_update_map_items takes the first second off as it sets it):
    a whole one that began in the watch, or what is left at the game's TICK of
    the one the level began with."""
    if asks < 0:
        return seen < 0
    return seen == asks - 1 or abs(asks - 1 - (tick or 0) // TICKS - seen) <= 2


def came_right(asks, tick):
    """Whether a wait that ran out at the level's TICK was one of ASKS seconds,
    which the level began with."""
    return asks >= 0 and abs(tick / TICKS - asks) <= CAME_SLACK


def judge_places(got):
    """What stands at each of the map's places against the settings."""
    out, objects = [], got["objects"]
    if not got["places"] or len(objects) != 12:
        return [("vehicles", "a map with places for them", "none", False)]
    others = got.get("others", [])
    for kind in sorted(CHOICES):
        those = [p for p in got["places"] if p[1] == kind and p[0] not in others]
        value = got["choices"][kind - 1]
        asked = CHOICES[kind].get(value)
        if not those:
            continue
        may = {None: None, NOTHING: [None], ANY: [objects[n] for n in CHOICES[kind].values() if n not in (ANY, NOTHING)]
               }.get(asked, [objects[asked]] if asked not in (None, NOTHING, ANY) else None)
        other = [p for p in those if may is not None and p[3] not in may]
        out.append(("places %d" % kind, "setting 0x%x at %d: %s at %d places" % (
            0x4b + kind, value, "the map's own" if may is None else "nothing" if asked == NOTHING else
            "one of several" if asked == ANY else "number %d of the rules' list" % asked, len(those)),
            "%d empty, %s" % (sum(p[3] is None for p in those), "as asked" if not other else "%d not as asked" % len(other)),
            not other))
    seconds = dict((p[0], p[2]) for p in got["places"])
    waits = [(waited(seconds[place], got["respawn"]), wait) for place, wait in got["waits"]]
    ended = {what: [(waited(seconds[place], got["respawn"]), tick) for place, tick in got.get(what, [])]
             for what in ("came", "again")}

    def after(what, words):
        ticks = sorted(tick for _, tick in ended[what])
        return "; %d %s, after %s s" % (len(ticks), words, ", ".join("%.1f" % (t / TICKS) for t in ticks)) if ticks else ""
    if waits:
        out.append(("respawn", "setting 0x4b at %d: %s" % (got["respawn"], ", ".join(
            "%s at %d" % ("never" if s < 0 else "%d s" % s, sum(w == s for w, _ in waits))
            for s in sorted(set(w for w, _ in waits)))), "the longest waits seen: %s" % ", ".join(
                map(str, sorted(set(w for _, w in waits)))) + after("came", "came") + after(
                    "again", "ran out with nothing to place and began again") + (
                    "; %d places of other game types" % len(others) if others else ""),
                    all(wait_right(a, b, got["tick"]) for a, b in waits) and all(
                        came_right(a, t) for those in ended.values() for a, t in those)))
    return out


def judge_variant(got, results):
    """The verdicts of a variant's reading among a run's RESULTS."""
    if got["what"] == "places":
        return judge_places(got)
    if got["what"] == "puts":
        return [("game variant", "setting 0x%x at %d, put there by the runner" % (setting, value),
                 "%d, where the menus had %d" % (after, before), after == value) for setting, value, before, after in got.get("puts", [])]
    now = values_of(got["bytes"])
    if got["what"] == "begins":
        return []
    first = [r for r in results if r.get("variant") == got["variant"] and
             r.get("what") in {"kept": ("begins",), "plays": ("kept", "puts")}[got["what"]]]
    before = values_of(first[-1]["bytes"]) if first else None if got["what"] == "kept" else got.get("before")
    if before is None:
        return [("game variant", "a reading before", "none", False)]
    before = dict((int(k), v) for k, v in before.items())
    if got["what"] == "kept":
        same = [k for k in now if before.get(k) == now[k]]
        asked = "each of its %d settings another value" % len(now)
        if set(SHARED) <= set(same):        # (a path plays the shared pages on one type only)
            same = [k for k in same if k not in SHARED]
            asked = "each of its %d settings but the shared pages' %d another value" % (len(now), len(SHARED))
        return [("game variant", asked, "every one has" if not same else
                 "the same as before: " + " ".join("0x%x" % k for k in same), not same)]
    other = [k for k in sorted(set(now) | set(before)) if before.get(k) != now.get(k)]
    return [("game variant", "the %d settings as they were kept" % len(before), "every one" if not other else
             ", ".join("0x%x %s, not %s" % (k, now.get(k), before.get(k)) for k in other), not other)]


def judge(got):
    """One measurement's verdicts: [(setting, what the profile asks, what the
    level showed, whether they agree)]."""
    profile, wanted = got["profile"], wanted_preferences(got["profile"])
    out = []

    def say(what, asks, shows, right):
        out.append((what, asks, shows, bool(right)))
    if "kept" in got:
        say("kept", "as the run before left it", "every setting" if not got["kept"] else ", ".join(
            "%s %s, not %s" % (k, now, before) for k, before, now in got["kept"]), not got["kept"])
    have = got["preferences"]
    axes = got.get("axes") or []
    drives = [axis_drives(a) for a in axes]
    names = AXES[wanted["sticks"]]
    turn = axes[names.index("turn")]["turn"] if len(axes) == 4 else 0.0
    look = axes[names.index("look")]["look"] if len(axes) == 4 else 0.0
    quickest = got.get("quickest") or [[1.0, 1.0], [1.0, 1.0]]
    say("look speed", "%d of 10: %g and %g degrees a second" % (profile["speed"], wanted["across"], wanted["up"]),
        "kept as %g and %g; the view turned %g across, %g up a second (%.2f and %.2f times)" % (
            have["across"], have["up"], abs(turn), abs(look), abs(turn) / wanted["across"], abs(look) / wanted["up"]),
        have["across"] == wanted["across"] and have["up"] == wanted["up"] and
        near(abs(turn), wanted["across"], quickest[0]) and near(abs(look), wanted["up"], quickest[1]))
    say("look inversion", "on" if profile["inverted"] else "off", "the stick up looks %s" % (
        "up" if look > 0 else "down" if look < 0 else "nowhere"), look and (look < 0) == profile["inverted"])
    say("stick layout", "%d: %s" % (wanted["sticks"], ", ".join(names)), ", ".join(drives), list(names) == drives)
    want = dict((b, sorted(a for a in range(16) if wanted["actions"][a] == BUTTONS.index(b))) for b in TRIED)
    other = [b for b in TRIED if want[b] != (got.get("buttons") or {}).get(b)]
    say("button layout", str(profile["buttons"]), "every button its action" if not other else "other actions: %s" % (
        ", ".join("%s %s for %s" % (b, (got.get("buttons") or {}).get(b), want[b]) for b in other)), not other)
    walk = got.get("walk") or {"pitch before": 0, "pitch after": 0, "levelling seen": False}
    went = abs(walk["pitch before"]) - abs(walk["pitch after"])
    # (the view comes back faster or slower with the ground and the walls: the game's own flag says it began)
    say("auto level", "on" if profile["auto level"] else "off", "the view's levelling %s in a walk that took it from "
        "%g to %g degrees" % ("began" if walk["levelling seen"] else "never began", walk["pitch before"],
                              walk["pitch after"]),
        abs(walk["pitch before"]) > 5 and walk["levelling seen"] == profile["auto level"] and
        (went > 0.2 if profile["auto level"] else abs(went) < 2))
    say("vibration", "off" if profile["vibration off"] else "on", "motors at %d of 65535 as it fired" % got.get(
        "motors", 0), (got.get("motors", 0) == 0) == profile["vibration off"])
    say("looks", " ".join(map(str, profile["looks"])), " ".join(map(str, got.get("looks") or [])),
        got.get("looks") == profile["looks"])
    voice = got.get("voice") or {}
    say("voice output", str(profile["voice output"]), "kept as %s" % voice.get("output") if voice.get("ready")
        else "voice is not started", not voice.get("ready") or voice.get("output") == profile["voice output"])
    say("subtitles", str(profile["subtitles"]), "shown" if got.get("subtitles") else "not shown", True)
    beside = got.get("others") or {}
    if beside.get("gamepads"):
        say("the others", "gamepads %s still" % ", ".join(map(str, beside["gamepads"])), "still" if not
            beside["stirred"] else "stirred: " + ", ".join(beside["stirred"]), not beside["stirred"])
    if got.get("variant as the session's") is not None:
        say("game variant", "the session's", "the same" if got["variant as the session's"] else "another",
            got["variant as the session's"])
    return out


def near(value, wanted, quickest):
    """Whether a measured speed is the WANTED one, between what a turn begins
    with and its QUICKEST, a tick of the ten either way."""
    return wanted * quickest[0] * 0.9 <= value <= wanted * quickest[1] * 1.1


def axis_drives(axis):
    """What one stick axis moved the most, in a word."""
    parts = {"turn": abs(axis["turn"]) / 40.0, "look": abs(axis["look"]) / 40.0, "ahead": abs(axis["ahead"]) * 2,
             "side": abs(axis["side"]) * 2}
    name = max(parts, key=parts.get)
    return name if parts[name] >= 0.5 else "nothing"


def keep(path, results, new):
    """Holds a run's first profile to the one the run before left in PATH
    (none for a NEW folder), then leaves its own last one there."""
    before = {}
    if not new and os.path.isfile(path):
        with open(path) as f:
            before = json.load(f)
    for pad in range(1, PADS + 1):
        done = [g for g in results or [] if g.get("profile") and g.get("pad", 1) == pad]
        name = "profile" if pad == 1 else "profile %d" % pad        # each gamepad's player has one of its own
        if done and before.get(name):
            done[0]["kept"] = [[k, v, done[0]["profile"].get(k)] for k, v in sorted(before[name].items())
                               if done[0]["profile"].get(k) != v]
        if done:
            before[name] = done[-1]["profile"]
    variants = before.setdefault("variants", {})
    for g in results or []:
        if g.get("what") == "plays" and g["variant"] in variants:
            g["before"] = variants[g["variant"]]
        elif g.get("what") == "kept":
            variants[g["variant"]] = values_of(g["bytes"])
    with open(path, "w") as f:
        json.dump(before, f, sort_keys=True)


def verdicts(results):
    """[(measurement, its verdicts)] of a run's measurements."""
    results = list(results or [])
    return [(g, g["said"] if "said" in g else judge_variant(g, results) if "bytes" in g else judge(g)) for g in results]


def lines(results):
    """The measurements in words for a path's table."""
    out = []
    for got, said in verdicts(results):
        if said:
            out.append("settings, %s (%stick %s):" % (got["name"], "gamepad %d, " % got["pad"] if got.get("pad", 1) > 1
                                                      else "", got.get("tick")))
        for what, asks, shows, right in said:
            out.append("  %-14s %s; %s: %s" % (what, asks, shows, "yes" if right else "WRONG"))
        level = got.get("level")
        if level:
            out.append("  %-14s %s; the first player has %d weapons, %s grenades, %s of life and shield" % (
                "in the level", ", ".join("%d %s of %d kinds" % (sum(n for _, n in level[k]), k, len(level[k]))
                                          for k in KINDS.values()), len(level.get("carried") or []),
                " and ".join(map(str, level.get("grenades") or [])), " and ".join(map(str, level.get("life") or []))))
    return out


def wrongs(results):
    """What the measurements found wrong, a line each."""
    return ["%s, measured (%s): asked %s; %s" % (what, got["name"], asks, shows)
            for got, said in verdicts(results) for what, asks, shows, right in said if not right]


import games                                                                                    # noqa: E402 (it reads this file's names)
