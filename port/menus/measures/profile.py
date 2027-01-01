"""Check how a player's profile settings affect the gamepad and what the level shows.
Save profiles and named game variants for comparison across runs."""
import json
import math
import os
import struct

from measures.layout import AXES, LOOKS_AT, LOOKS_SIZE, MAP_GLOBALS, MAP_LANGUAGE, TRIED
from measures.variant import values_of
from runner.gamepads import BUTTONS, PADS
from runner.memory import read_word

KEPT_FILE = "settings.json"  # profiles and named variants in a folder of kept saves
FLAGS_AT, BUTTONS_AT, STICKS_AT, SPEED_AT = 0xfc, 0x100, 0x101, 0x102
MASK_AT, OUTPUT_AT, OFFLINE_AT, SUBTITLES_AT = 0x148, 0x14c, 0x150, 0x151
# player_slot_apply_gamepad_settings: the ten speeds, degrees a second
SPEEDS_ACROSS = tuple(80.0 + 20.0 * i for i in range(10))
SPEEDS_UP = tuple(40.0 + 10.0 * i for i in range(10))
# input_preferences_set_defaults gives each of the sixteen actions a button by index in BUTTONS.
# LAYOUTS gives the changes made by player_slot_apply_gamepad_settings as {action: button}.
ACTIONS = (0, 4, 2, 3, 1, 5, 6, 7, 12, 13, 14, 15, 10, 11, 0, 1)
ACTION_COUNT = len(ACTIONS)
JUMP, INTERACT, MELEE, GRENADE, FIRE, ZOOM = 0, 2, 4, 6, 7, 11
LAYOUTS = ({}, {GRENADE: 7, FIRE: 6}, {MELEE: 6, GRENADE: 1}, {MELEE: 15, ZOOM: 1})
LANGUAGE_COUNT = 9
# Compare angular speed in degrees per second with movement as a fraction of full stick travel.
ANGULAR_SPEED_SCALE, MOVEMENT_SCALE = 40.0, 2
MIN_RESPONSE = 0.5
MIN_TURN_DEGREES = 3
# Degrees from level at the start of a walk and the required change with auto level on or off.
MIN_START_PITCH, MIN_LEVEL_GAIN, MAX_LEVEL_DRIFT = 5, 0.2, 2


def read_profile(raw):
    """A profile's settings from its bytes (PROFILE_SIZE of them)."""
    flags, = struct.unpack_from("<I", raw, FLAGS_AT)
    mask, output = struct.unpack_from("<ii", raw, MASK_AT)
    return {"inverted": bool(flags & 1), "vibration off": bool(flags & 2), "flight inverted": bool(flags & 4),
            "auto level": bool(flags & 8), "buttons": raw[BUTTONS_AT], "sticks": raw[STICKS_AT],
            "speed": raw[SPEED_AT], "looks": list(raw[LOOKS_AT:LOOKS_AT + LOOKS_SIZE]), "voice mask": mask,
            "voice output": output, "appear offline": bool(raw[OFFLINE_AT]), "subtitles": raw[SUBTITLES_AT]}


def spoken_language(probe):
    """Return the map's spoken language, falling back to language zero for an unreadable or unknown value."""
    world = read_word(probe.mem, probe.at(MAP_GLOBALS))
    spoken = read_word(probe.mem, (world or 0) + MAP_LANGUAGE)
    return spoken if spoken is not None and spoken < LANGUAGE_COUNT else 0


def want_subtitles(settings, same_language):
    """Any profile set to On (1) requests subtitles. Default (0) requests them when the languages differ."""
    return 1 in settings or 0 in settings and not same_language


def wanted_preferences(profile):
    """The gamepad preferences player_slot_apply_gamepad_settings makes of a profile."""
    row = min(max(profile["speed"], 1), 10) - 1
    actions = list(ACTIONS)
    for action, button in LAYOUTS[profile["buttons"] if profile["buttons"] < 4 else 0].items():
        actions[action] = button
    return {"across": SPEEDS_ACROSS[row], "up": SPEEDS_UP[row], "actions": actions,
            "sticks": min(profile["sticks"], 3), "inverted": profile["inverted"]}


def read_preferences(raw):
    """Decode the game's active gamepad preferences for comparison with wanted_preferences."""
    across, up = struct.unpack_from("<ff", raw, 0)
    sticks, inverted = struct.unpack_from("<hB", raw, 0x18)
    return {"across": across, "up": up, "actions": list(raw[8:8 + ACTION_COUNT]), "sticks": sticks, "inverted": bool(inverted)}


def angle_between(before, after):
    """Return the shortest signed angle in degrees from BEFORE to AFTER, both given in radians."""
    return math.degrees((after - before + math.pi) % (2 * math.pi) - math.pi)


def view_speed(path, which, likely):
    """Return signed degrees per second from PATH samples of (real seconds, yaw, pitch). WHICH selects yaw (1)
    or pitch (2). The view turns with real frame time, even when the game runs fewer ticks.
    A slow frame can span half a turn or more. Try both directions and choose the turns closest to LIKELY
    degrees per second. Zero disables this correction.
    Measure from 50% to 90% of the angular travel to skip acceleration and the pitch limit.
    Use the whole path if that interval has fewer than two samples.
    Return 0.0 if the view never gets 3 degrees from its starting angle."""
    ways = []
    for side in (1, -1):
        way, off = [0.0], 0.0
        for a, b in zip(path, path[1:]):
            step, wanted = angle_between(a[which], b[which]), side * likely * (b[0] - a[0])
            if likely and step:
                step = min((step + 360 * k for k in range(-4, 5)), key=lambda angle: abs(angle - wanted))
                off += abs(step - wanted)
            way.append(way[-1] + step)
        ways.append((off, way))
    way = min(ways)[1]
    whole = max(way, key=abs)
    if abs(whole) < MIN_TURN_DEGREES:
        return 0.0
    part = [(p[0], w) for p, w in zip(path, way) if 0.5 <= w / whole <= 0.9]
    if len(part) < 2:
        part = [(p[0], w) for p, w in zip(path, way)]
    return (part[-1][1] - part[0][1]) / max(part[-1][0] - part[0][0], 0.01)


def judge_profile(got):
    """One measurement's verdicts: [(setting, what the profile asks, what the level showed, whether the check passes)].
    GOT is the record that gamepad.profile_measurement made. Subtitles are reported without a check."""
    said = (judge_kept(got) + judge_sticks(got) + judge_buttons(got) + judge_walk(got) +
            judge_vibration_looks_and_voice(got) + judge_beside(got))
    return [(what, asks, shows, bool(right)) for what, asks, shows, right in said]


def judge_kept(got):
    """In a second run on the same profile: whether every setting is as the first left it."""
    if "kept" not in got:
        return []
    return [("kept", "as the run before left it", "every setting" if not got["kept"] else ", ".join(
        "%s %s, not %s" % (k, now, before) for k, before, now in got["kept"]), not got["kept"])]


def judge_sticks(got):
    """How fast the view turns, which way is up, and what each axis of the two sticks moves."""
    profile, wanted, have = got["profile"], wanted_preferences(got["profile"]), got["preferences"]
    axes, names = got.get("axes") or [], AXES[wanted["sticks"]]
    drives = [axis_drives(a) for a in axes]
    turn = axes[names.index("turn")]["turn"] if len(axes) == 4 else 0.0
    look = axes[names.index("look")]["look"] if len(axes) == 4 else 0.0
    quickest = got.get("quickest") or [[1.0, 1.0], [1.0, 1.0]]
    return [
        ("look speed", "%d of 10: %g and %g degrees a second" % (profile["speed"], wanted["across"], wanted["up"]),
         "kept as %g and %g; the view turned %g across, %g up a second (%.2f and %.2f times)" % (
             have["across"], have["up"], abs(turn), abs(look), abs(turn) / wanted["across"], abs(look) / wanted["up"]),
         have["across"] == wanted["across"] and have["up"] == wanted["up"] and
         speed_matches(abs(turn), wanted["across"], quickest[0]) and
         speed_matches(abs(look), wanted["up"], quickest[1])),
        ("look inversion", "on" if profile["inverted"] else "off",
         "the stick up looks %s" % ("up" if look > 0 else "down" if look < 0 else "nowhere"),
         look and (look < 0) == profile["inverted"]),
        ("stick layout", "%d: %s" % (wanted["sticks"], ", ".join(names)), ", ".join(drives), list(names) == drives)]


def judge_buttons(got):
    """Which actions each button in TRIED makes."""
    asks, has = wanted_preferences(got["profile"])["actions"], got.get("buttons") or {}
    want = {b: [action for action, button in enumerate(asks) if BUTTONS[button] == b] for b in TRIED}
    other = ["%s %s for %s" % (b, has.get(b), want[b]) for b in TRIED if want[b] != has.get(b)]
    return [("button layout", str(got["profile"]["buttons"]),
             "other actions: " + ", ".join(other) if other else "every button its action", not other)]


def judge_walk(got):
    """Whether the view levels itself in a walk when the setting is on, and only then.
    The game's flag must appear during the walk with auto level on and stay clear with it off.
    The walk must begin more than 5 degrees off level. With the setting on, the view must come back by more than 0.2
    degrees. With it off, the distance from level must change by less than 2 degrees."""
    on = got["profile"]["auto level"]
    walk = got.get("walk") or {"pitch before": 0, "pitch after": 0, "levelling seen": False}
    before, after, began = walk["pitch before"], walk["pitch after"], walk["levelling seen"]
    gain = abs(before) - abs(after)
    motion_ok = gain > MIN_LEVEL_GAIN if on else abs(gain) < MAX_LEVEL_DRIFT
    return [("auto level", "on" if on else "off",
             "the view's levelling %s in a walk that took it from %g to %g degrees" % (
                 "began" if began else "never began", before, after),
             abs(before) > MIN_START_PITCH and began == on and motion_ok)]


def judge_vibration_looks_and_voice(got):
    """The motors as the player fires, its colors and emblem, its voice, and the expected subtitles."""
    profile, motors, voice = got["profile"], got.get("motors", 0), got.get("voice") or {}
    return [
        ("vibration", "off" if profile["vibration off"] else "on", "motors at %d of 65535 as it fired" % motors,
         (motors == 0) == profile["vibration off"]),
        ("looks", " ".join(map(str, profile["looks"])), " ".join(map(str, got.get("looks") or [])),
         got.get("looks") == profile["looks"]),
        ("voice output", str(profile["voice output"]),
         "kept as %s" % voice.get("output") if voice.get("ready") else "voice is not started",
         not voice.get("ready") or voice.get("output") == profile["voice output"]),
        ("subtitles", str(profile["subtitles"]), "shown" if got.get("subtitles") else "not shown", True)]


def judge_beside(got):
    """What is not this profile's: the other gamepads, which must stay still, and the variant that is played."""
    beside, same, out = got.get("others") or {}, got.get("variant as the session's"), []
    if beside.get("gamepads"):
        out.append(("the others", "gamepads %s still" % ", ".join(map(str, beside["gamepads"])),
                    "stirred: " + ", ".join(beside["stirred"]) if beside["stirred"] else "still",
                    not beside["stirred"]))
    if same is not None:
        out.append(("game variant", "the session's", "the same" if same else "another", same))
    return out


def speed_matches(value, wanted, quickest):
    """Checks whether the measured view speed VALUE is in the expected range for WANTED.
    QUICKEST gives the initial and maximum speed multipliers. Allows 10% beyond either bound."""
    return wanted * quickest[0] * 0.9 <= value <= wanted * quickest[1] * 1.1


def axis_drives(axis):
    """The strongest scaled response to one stick axis, or "nothing" below MIN_RESPONSE."""
    parts = {"turn": abs(axis["turn"]) / ANGULAR_SPEED_SCALE, "look": abs(axis["look"]) / ANGULAR_SPEED_SCALE,
             "ahead": abs(axis["ahead"]) * MOVEMENT_SCALE, "side": abs(axis["side"]) * MOVEMENT_SCALE}
    name = max(parts, key=parts.get)
    return name if parts[name] >= MIN_RESPONSE else "nothing"


def keep_profiles(path, results, new):
    """Compare each gamepad's first profile with its saved profile and save its last one in PATH.
    Also keep named variants for later playback checks. Add comparisons and earlier readings to RESULTS.
    NEW starts without saved readings."""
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
