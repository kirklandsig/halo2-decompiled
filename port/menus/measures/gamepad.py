"""The {probe NAME} step measures how the game responds to one gamepad's sticks and buttons and records
the player's profile."""
import struct

from measures.layout import (
    AXES, GAMEPAD_PREFERENCES, LANGUAGE, LOOKS_SIZE, MAP_GLOBALS, PLAYERS, PLAYERS_MOST,
    PLAYER_LOOKS, PLAYER_SIZE, PLAYER_UNIT, PREFERENCES_SIZE, PROBE_MOST, PROFILE, PROFILE_SIZE, SCENARIO, TRIED,
    VOICE, VOICE_ENGINE)
from measures.level_things import level_census
from measures.profile import (
    ACTION_COUNT, FIRE, read_preferences, read_profile, spoken_language, view_speed, want_subtitles, wanted_preferences)
from measures.variant import VARIANT_AT, VARIANT_SIZE
from runner.facts import GAME_OPTIONS, SESSION_VARIANT, VARIANT_ENGINE
from runner.gamepads import BUTTONS, INPUT
from runner.memory import read_block, read_word
from runner.screens import POOL_DATA
from runner.session import PLAYER_SLOTS, SLOT_SIZE

# A sweep is one full push of a stick axis. To give a speed, a sweep that turns or tilts the view needs this many
# readings in which the view has changed. A machine that keeps up gives 15 to 90.
VIEWS_LEAST = 12
SWEEPS_MOST = 3             # the most tries to get that many readings
RUMBLE_AT = 0x19c                                       # s_input_globals::rumble, two words a gamepad
VOICE_PORTS, VOICE_READY = 0x130, 0x140
VOICE_READ_SIZE = 0x14
# The map's look settings (player_control_read_gamepad) hold the stick response curve's count and address.
# The yaw and pitch ramps each give the time to reach full speed and the speed multiplier.
MAP_LOOK, LOOK_CURVE, LOOK_HOLDS = 0xf4, 0x74, (0x4c, 0x54)
# a full push along each stick axis as (stick, x, y), in the order of a row of AXES in layout.py
AXIS_STEPS = (("left", 1, 0), ("left", 0, 1), ("right", 1, 0), ("right", 0, 1))


def read_pad_profile(probe, pad):
    """Read the profile from the player slot for gamepad PAD, numbered from zero."""
    slot = probe.at(PLAYER_SLOTS) + pad * SLOT_SIZE
    return read_profile(read_block(probe.mem, slot + PROFILE, PROFILE_SIZE))


def quickest_turns(probe):
    """Return the full-stick speed multipliers for yaw and pitch, each [initial, maximum], or None."""
    world = read_word(probe.mem, probe.at(MAP_GLOBALS))
    look = world and read_word(probe.mem, world + MAP_LOOK)
    raw = read_block(probe.mem, look, LOOK_HOLDS[1] + 8)
    curve = read_block(probe.mem, look and look + LOOK_CURVE, 8)
    count, places = struct.unpack("<hxxI", curve) if raw and curve else (0, 0)
    last = read_block(probe.mem, places and count > 0 and places + (count - 1) * 4, 4)
    if last is None:
        return None
    full, = struct.unpack("<f", last)
    return [[full, full * max(struct.unpack_from("<ff", raw, at)[1], 1.0)] for at in LOOK_HOLDS]


def motor_speed(probe):
    raw = read_block(probe.mem, probe.at(INPUT) + RUMBLE_AT + probe.pad * 4, 4)
    return max(struct.unpack("<HH", raw)) if raw else 0


def aim_view(probe, look, pitch):
    """Aim the view toward PITCH degrees unless it is already within four degrees.
    LOOK gives the stick name and the direction that moves the view up.
    Use half stick travel to keep each tick's movement small. Release the
    stick when the view reaches or passes the target or after 150 ticks."""
    side = 1 if pitch > probe.pitch() else -1
    if abs(probe.pitch() - pitch) > 4:
        probe.pad_line("stick %s 0 %g" % (look[0], 0.5 * side * look[1]))
        yield probe.until(lambda: (probe.pitch() - pitch) * side >= 0, 150)
        probe.pad_line("stick %s 0 0" % look[0])
        yield probe.ticks(6)


def controlled_unit(probe):
    """Return the unit controlled by the measured gamepad, or -1 if absent or unreadable."""
    control = probe.control()
    return control.unit if control else -1


def read_without_hands(probe, got, profile):
    """Add the level contents, voice, subtitles, appearance and variant to GOT without moving the controls."""
    got["level"] = level_census(probe)
    voice, engine = probe.at(VOICE), probe.at(VOICE_ENGINE)
    raw = read_block(probe.mem, voice and voice + VOICE_PORTS, VOICE_READ_SIZE)
    got["voice"] = None if raw is None else {
        "output": struct.unpack_from("<i", raw, probe.pad * 4)[0], "ready": bool(raw[VOICE_READY - VOICE_PORTS]),
        "engine": engine is not None}
    language = read_word(probe.mem, probe.at(LANGUAGE))
    spoken = spoken_language(probe) if read_word(probe.mem, probe.at(SCENARIO)) else 0
    same_language = language == spoken
    got["subtitles"] = want_subtitles([profile["subtitles"]], same_language)
    got["same language"] = same_language
    pool = read_word(probe.mem, probe.at(PLAYERS))
    data = read_word(probe.mem, pool + POOL_DATA) if pool else None
    unit = controlled_unit(probe)

    # Match the controlled unit to its player record. Fall back to the gamepad number if there is no match.
    mine = [i for i in range(PLAYERS_MOST) if data and unit != -1 and
            read_word(probe.mem, data + i * PLAYER_SIZE + PLAYER_UNIT) == unit & 0xffffffff]
    raw = read_block(probe.mem, data and data + (mine or [probe.pad])[0] * PLAYER_SIZE + PLAYER_LOOKS, LOOKS_SIZE)
    got["looks"] = list(raw) if raw else None
    options = read_word(probe.mem, probe.at(GAME_OPTIONS))
    raw = read_block(probe.mem, options and options + VARIANT_AT, VARIANT_SIZE)
    got["variant"] = raw.hex() if raw else None
    session = probe.session(probe.mem)
    kept = read_block(probe.mem, session and session + SESSION_VARIANT, VARIANT_SIZE)
    got["variant as the session's"] = (
        None if raw is None or kept is None else raw[VARIANT_ENGINE:] == kept[VARIANT_ENGINE:])


def sweep_axis(probe, axis, drives, look, likely):
    """Push AXIS (stick, x, y) alone and return the view speeds and movement inputs.
    DRIVES names the expected action. LOOK gives the pitch stick and its up direction.
    LIKELY is the expected yaw speed in degrees per second."""
    stick, x, y = axis
    sweeps = []
    for _ in range(SWEEPS_MOST):
        # Start near the opposite pitch limit to give the look stick room to move, even when inverted.
        yield from aim_view(probe, look, -70.0 * look[1] if drives == "look" else 0.0)
        probe.pad_line("stick %s %d %d" % (stick, x, y))
        path, moves = [], [0.0, 0.0]

        def sample():
            control = probe.control()
            if control:
                moves[:] = control.ahead, control.side
                view = control.yaw, control.pitch
                if not path or view != path[-1][1:]:
                    path.append((probe.now, *view))
        # (the turn goes on for longer, past its run-up; the look comes to its limit)
        yield probe.seconds(3.0 if drives == "turn" else 1.5, sample)
        probe.pad_line("stick %s 0 0" % stick)
        sweeps.append((round(view_speed(path, 1, likely), 1), round(view_speed(path, 2, 0.0), 1)))
        # Retry a turn or look with too few samples. If all tries fall short, take the median of each speed.
        if drives not in ("turn", "look") or len(path) >= VIEWS_LEAST:
            sweeps = sweeps[-1:]
            break
        yield probe.ticks(6)
    turn, look_speed = (sorted(way)[len(sweeps) // 2] for way in zip(*sweeps))
    yield probe.ticks(6)
    return {"stick": stick, "x": x, "y": y, "views": len(path), "turn": turn, "look": look_speed,
            "ahead": round(moves[0], 2), "side": round(moves[1], 2)}


def walk_ahead(probe, stick, look):
    """A look up, then a walk with no hand on the look: whether the view levels itself."""
    yield from aim_view(probe, look, 30.0)
    before, levelled = probe.pitch(), False
    probe.pad_line("stick %s 0 1" % stick)

    def walked():
        nonlocal levelled
        control = probe.control()
        if control and control.can_level:
            levelled = True
        return abs(probe.pitch()) < abs(before) / 2
    yield probe.until(walked, 200)
    probe.pad_line("stick %s 0 0" % stick)
    after = probe.pitch()
    yield probe.ticks(10)
    return {"pitch before": round(before, 1), "pitch after": round(after, 1), "levelling seen": levelled}


def try_button(probe, button):
    """BUTTON alone: the actions the game reads it as."""
    probe.pad_line("down %s" % button)
    pressed = set()

    def held():
        raw = probe.mapped()
        if raw:
            pressed.update(i for i in range(ACTION_COUNT) if raw[i])
        return pressed
    # (the game reads the gamepad once a frame, and a slow frame is many ticks)
    yield probe.until(held, 30)
    yield probe.ticks(3, held)
    probe.pad_line("up %s" % button)
    actions = sorted(pressed)
    yield probe.until(lambda: not any((probe.mapped() or b"")[:ACTION_COUNT]), 30)
    yield probe.ticks(3)
    return actions


def fire_weapon(probe, button):
    """Fire the weapon with BUTTON and return the highest speed either gamepad motor reaches."""
    fastest = 0

    def sample():
        """Keep the highest speed either motor reaches during the shot."""
        nonlocal fastest
        fastest = max(fastest, motor_speed(probe))

    probe.pad_line("down %s" % button)
    yield probe.ticks(45, sample)
    probe.pad_line("up %s" % button)
    yield probe.ticks(20)
    return fastest


def profile_measurement(probe):
    """For {probe NAME}, yield waits while testing each stick axis, the buttons in TRIED and vibration.
    Record the responses alongside the player's profile and the game's active preferences."""
    began, deadline = probe.now, probe.now + PROBE_MOST
    yield lambda: controlled_unit(probe) != -1 or probe.now > deadline
    yield probe.ticks(45)
    # The JSON table includes "second" even though this measurement records only the game tick.
    got = {"name": probe.name, "second": None, "tick": probe.tick, "pad": probe.pad + 1}
    probe.results.append(got)
    probe.others, probe.stirred, probe.watched_pads = {}, set(), set()
    profile = got["profile"] = read_pad_profile(probe, probe.pad)
    got["preferences"] = read_preferences(read_block(
        probe.mem, probe.at(GAMEPAD_PREFERENCES) + probe.pad * PREFERENCES_SIZE, PREFERENCES_SIZE))
    got["quickest"] = quickest_turns(probe)
    read_without_hands(probe, got, profile)
    wanted = wanted_preferences(profile)
    names = AXES[wanted["sticks"]]
    # The yaw speed to expect: the profile's, times the mean of the initial and the maximum multiplier.
    likely = wanted["across"] * sum((got["quickest"] or [[1.0, 1.0]])[0]) / 2
    look = AXIS_STEPS[names.index("look")][0], -1 if wanted["inverted"] else 1
    got["axes"] = []
    for axis, drives in zip(AXIS_STEPS, names):
        got["axes"].append((yield from sweep_axis(probe, axis, drives, look, likely)))
    got["walk"] = yield from walk_ahead(probe, AXIS_STEPS[names.index("ahead")][0], look)
    got["buttons"] = {}
    for button in TRIED:
        got["buttons"][button] = yield from try_button(probe, button)
    # (one of them throws a grenade, and a wall near by can send it back: the player has to be there to fire)
    yield probe.until(lambda: controlled_unit(probe) != -1, 600)
    yield probe.ticks(20)
    got["motors"] = yield from fire_weapon(probe, BUTTONS[wanted["actions"][FIRE]])
    got["took"] = round(probe.now - began, 1)
    probe.others = None
    got["others"] = {"gamepads": sorted(p + 1 for p in probe.watched_pads), "stirred": sorted(probe.stirred)}
