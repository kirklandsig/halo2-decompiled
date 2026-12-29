"""Check how the runner measures player settings and game variants.

Start with the_settings_readings_are_where_the_source_keeps_them for the source layout.
a_level_shows_what_each_setting_does tests profiles in a simulated level.
a_variant_is_held_to_the_one_that_was_kept checks saved variants.
every_value_put_into_a_variant_is_one_the_game_keeps checks the values in the scripts.
every_place_holds_what_its_setting_asks checks vehicles and respawn times.
"""
import os
import re
import struct
import subprocess
import sys
import tempfile
from typing import NamedTuple

from measures.game import (
    ASSAULT, CTF, EXTRAS, JUGGERNAUT, KING, ODDBALL, SLAYER, TERRITORIES, WEAPONS_LISTED, Level)
from measures.gamepad import RUMBLE_AT, VIEWS_LEAST, read_without_hands
from measures.layout import (
    AXES, CONTROL_ANGLES, CONTROL_FIRST, CONTROL_SIZE, ENGINE, HEADER_SIZE, LANGUAGE, LOOKS_AT, LOOKS_SIZE, MAP_GLOBALS,
    MAP_LANGUAGE, OBJECTS, PLAYER_SIZE, PLAYER_UNIT, PROFILE_SIZE, RULES_DATA, RULES_OBJECTS, RULES_TAG, SCENARIO, TICKS)
from measures.places import (
    ANY, CHOICES, NOTHING, PLACES, PLACES_FILLED, PLACE_GROUP, PLACE_KIND, PLACE_SECONDS, PLACE_SIZE, RESPAWN_AT,
    RULES_OBJECT_COUNT, STATES_AT, STATE_SIZE, SavedPlace, named_things, respawn_seconds, wait_right, watch_map_places)
from measures.probe import Probe, probe_name
from measures.profile import (
    BUTTONS_AT, FLAGS_AT, KEPT_FILE, LAYOUTS, MASK_AT, OFFLINE_AT, OUTPUT_AT, SPEEDS_ACROSS, SPEEDS_UP, SPEED_AT,
    STICKS_AT, SUBTITLES_AT, judge_buttons, keep_profiles)
from measures.variant import COMMON, FIELDS, NOT_OFFERED, OFFERED, SHARED, VARIANT_AT, VARIANT_SIZE, variant_values
from measures.walking import walking_controls
from measures.words import is_finished, measurement_faults, measurement_lines
from runner.facts import EDITED_VARIANT, TAGS, TAG_DATA, TAG_SIZE, VARIANT_ENGINE
from runner.gamepads import PADS
from runner.memory import write_memory
from runner.screens import MANAGER, POOL_DATA, POOL_MAXIMUM
from runner.source_numbers import source_in_numbers
from tests.common import (
    check, field_places, hold_places, read_source, replaced, scratch_root, scripts, variant_setting_fields)
from tests.made_up import PlayedLevel


@check
def the_settings_readings_are_where_the_source_keeps_them():
    """Check the runner's field offsets, variant settings and gamepad preferences against the game's source.
    Clang gives the field offsets for the console's record layout.
    Compare the variant fields with the game's settings table.
    Compare look speeds, button layouts and actions with the code that applies a player's profile."""
    settings = variant_setting_fields()
    for setting, field in FIELDS.items():
        assert settings[setting] == field, "setting 0x%x is %s, not %s" % (setting, settings[setting], field)
    offered = set(COMMON).union(*OFFERED.values())
    assert len(offered) == 92 and offered <= set(FIELDS), len(offered)
    text = source_in_numbers("player_slot_state.cpp")
    made = text[text.index("\nvoid player_slot_apply_gamepad_settings("):]
    made = made[:made.index("\n}")]
    for name, speeds in (("horizontal", SPEEDS_ACROSS), ("vertical", SPEEDS_UP)):
        listed = re.search(r"look_sensitivity_%s = (g_\w+)\[" % name, made).group(1)
        listed = re.search(r"%s\[\w*\] =\s*\{(.*?)\}" % listed, text, re.S).group(1)
        assert tuple(float(x.strip().rstrip("f")) for x in listed.split(",") if x.strip()) == speeds, listed
    cases = {}
    for case, body in re.findall(r"case (\d):(.*?)break;", made, re.S):
        cases[int(case)] = dict((int(a), int(b)) for a, b in re.findall(r"button_map\[(\d+)\] = (\d+);", body))
    assert (cases[1], cases[2], cases[3]) == LAYOUTS[1:], cases
    # The last field of the player's appearance is the emblem flag, immediately after the two emblem bytes.
    emblem_flag = re.search(r"byte emblems\[2\];\s*bool (\w+);", source_in_numbers("screen_widgets.h")).group(1)
    holds = [("offsetof(s_player_profile_settings, controller_flags)", FLAGS_AT),
             ("offsetof(s_player_profile_settings, button_layout)", BUTTONS_AT),
             ("offsetof(s_player_profile_settings, thumbstick_layout)", STICKS_AT),
             ("offsetof(s_player_profile_settings, look_sensitivity)", SPEED_AT),
             ("offsetof(s_player_profile_settings, colors)", LOOKS_AT),
             ("offsetof(s_player_profile_settings, %s) + 1" % emblem_flag, LOOKS_AT + LOOKS_SIZE),
             ("offsetof(s_player_profile_settings, voice_mask)", MASK_AT),
             ("offsetof(s_player_profile_settings, voice_output)", OUTPUT_AT),
             ("offsetof(s_player_profile_settings, appear_offline)", OFFLINE_AT),
             ("offsetof(s_player_profile_settings, subtitles)", SUBTITLES_AT),
             ("sizeof(s_player_profile_settings)", PROFILE_SIZE),
             ("offsetof(s_player_control_globals_view, entries)", CONTROL_FIRST),
             ("sizeof(s_player_control_view)", CONTROL_SIZE),
             ("offsetof(s_player_control_view, yaw)", CONTROL_ANGLES),
             ("offsetof(s_input_globals, rumble)", RUMBLE_AT),
             ("offsetof(s_record_pool, maximum_count)", POOL_MAXIMUM), ("offsetof(s_record_pool, data)", POOL_DATA),
             ("sizeof(s_object_header_view)", HEADER_SIZE),
             ("offsetof(c_window_manager, edited_variant)", EDITED_VARIANT),
             ("offsetof(s_game_variant, rule_flags)", FIELDS[0xb][1])]
    hold_places(["base_definitions.h", "globals.h", "screen_widgets.h", "window_channels.h", "data_array.h",
                 "slot_handler.h"],
                holds)


@check
def a_level_shows_what_each_setting_does():
    """Check that the runner accepts a simulated level that follows the player's profile.
    If a saved setting has no effect, the runner must report only that setting unless it is the stick layout.
    A wrong stick layout can also cause faults in look speed, look inversion and auto level."""
    asked = [{}, {"sticks": 1, "buttons": 2, "speed": 8, "inverted": True, "auto level": True, "vibration off": True},
             {"sticks": 2, "buttons": 1, "speed": 1}, {"sticks": 3, "buttons": 3, "speed": 10, "inverted": True}]
    for settings in asked:
        results = PlayedLevel(**settings).measure()
        assert len(results) == 1 and is_finished(results[0]), results
        wrong = measurement_faults(results)
        assert not wrong, (settings, wrong)
        lines = measurement_lines(results)
        assert len(lines) == 12, lines
    # A brief peak still counts even when both motors stop before the measurement ends.
    speeds = iter((0, 150, 40))
    with replaced(motor_speed=lambda probe: next(speeds, 0)):
        assert PlayedLevel().measure()[0]["motors"] == 150
    # (a slow frame's view turns far at once, and its ticks are two at most)
    for frames in ((3,), (1, 2, 1, 7), (12, 1, 1)):
        for settings in asked:
            wrong = measurement_faults(PlayedLevel(**settings).measure(frames=frames))
            assert not wrong, (frames, settings, wrong)
    # (a machine that stalls for a while: with no least number of views, the sweep keeps the FEW that fell in it;
    # with the runner's own VIEWS_LEAST it tries up to three sweeps and takes the median speeds if all fall short)
    for stalled, sweep, few in ((40, "turn", 5), (52, "look", 3)):
        for least, right in ((0, lambda views: views == few), (VIEWS_LEAST, lambda views: views >= VIEWS_LEAST)):
            with replaced(VIEWS_LEAST=least):
                results = PlayedLevel(speed=1).measure(frames=(20,) * stalled + (1,) * 7000)
                views = results[0]["axes"][AXES[0].index(sweep)]["views"]
                wrong = measurement_faults(results)
                assert right(views) and not wrong, (stalled, sweep, views, wrong)
    # (a late look and the next one right after it: one sweep then shows twice the speed, the middle of three does not)
    slow = {"frames": (4, 8, 8, 4, 5), "looks": (20, 8, 30, 20, 1, 20)}
    wrong = measurement_faults(PlayedLevel().measure(**slow))
    assert not wrong, wrong
    # (between two levels there is no tick: a wait that began in the first is not over there, and nothing breaks)
    probe = Probe(None, None, None)
    probe.steps, probe.name, probe.tick = iter([None]), "game holds 4b", 500
    probe.wait = probe.ticks(20)
    probe.look(None, None, 1.0)
    assert probe.active and probe.wait is not None
    probe.look(None, 3, 2.0)
    assert probe.active and probe.wait is None
    for fault, says in (("speed", "look speed"), ("inversion", "look inversion"), ("sticks", "stick layout"),
                        ("auto level", "auto level"), ("vibration", "vibration"), ("looks", "looks")):
        wrong = measurement_faults(PlayedLevel((fault,), **asked[1]).measure())
        assert any(w.startswith(says + ", ") for w in wrong), (fault, wrong)
        if fault != "sticks":       # (sticks that change places take the look's speeds with them)
            assert len(wrong) == 1, (fault, wrong)


@check
def a_button_reports_all_its_actions_in_order():
    """A reversed pair of actions and a missing button both appear in the layout fault."""
    got = PlayedLevel().measure()[0]
    got["buttons"]["a-button"] = [14, 0]
    del got["buttons"]["b-button"]
    assert judge_buttons(got) == [
        ("button layout", "0", "other actions: a-button [14, 0] for [0, 14], b-button None for [4, 15]", False)]


@check
def each_gamepad_at_one_screen_is_measured_alone():
    """The measurement of each of four players at one screen: the settings read, the lines played and the looks compared
    are that gamepad's, and a view that turns with another player's stick is named."""
    asked = {"sticks": 1, "buttons": 2, "speed": 8, "inverted": True}
    for pad in range(PADS):
        results = PlayedLevel(pad=pad, **asked).measure()
        wrong = measurement_faults(results)
        assert not wrong, (pad, wrong)
        assert results[0]["pad"] == pad + 1 and results[0]["profile"]["speed"] == 8, results
        assert results[0]["others"] == {"gamepads": [p + 1 for p in range(4) if p != pad], "stirred": []}, results
        title = measurement_lines(results)[0]
        assert ("gamepad %d" % (pad + 1) in title) == bool(pad), title
        wrong = measurement_faults(PlayedLevel(("others",), pad=pad, **asked).measure())
        assert len(wrong) == 1 and wrong[0].startswith("the others, ") and "view" in wrong[0], (pad, wrong)
        assert any(w.startswith("looks, ") for w in measurement_faults(PlayedLevel(("looks",), pad=pad).measure())), pad
    # A walker can control a different pad from the one that issued the step.
    level = PlayedLevel(pad=2, **asked)
    probe = Probe(None, level.names.get, None, pad=2)
    probe.mem = level
    axes, jump, up = walking_controls(probe)
    assert (axes["ahead"][0], jump, up) == ("right", "a-button", -1)
    axes, jump, up = walking_controls(probe, 0)
    assert (axes["ahead"][0], jump, up) == ("left", "a-button", 1)
    # each gamepad's player is held to the profile that gamepad had before
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        path = os.path.join(d, KEPT_FILE)
        keep_profiles(path, [g for pad in (0, 2) for g in PlayedLevel(pad=pad, speed=pad + 4).measure()], True)
        again = [g for pad in (0, 2) for g in PlayedLevel(pad=pad, speed=4).measure()]
        keep_profiles(path, again, False)
        words = measurement_faults(again)
        assert len(words) == 1 and "speed 4, not 6" in words[0], words


@check
def a_players_appearance_follows_the_controller_between_lives():
    level = PlayedLevel(pad=0)
    probe = Probe(None, level.names.get, lambda mem: level.session)
    probe.mem = level
    # Pad zero owns the last player record. The first belongs to someone else.
    player = level.data + (PADS - 1) * PLAYER_SIZE
    level.put(player + PLAYER_UNIT, "<i", -1)
    level.put(level.control + CONTROL_FIRST + (PADS - 1) * CONTROL_SIZE, "<i", -1)
    got = {}
    read_without_hands(probe, got, level.settings)
    assert got["looks"] == list(range(1, LOOKS_SIZE + 1)), got["looks"]
    level.put(player, "<h", 0)
    read_without_hands(probe, got, level.settings)
    assert got["looks"] is None


@check
def automatic_subtitles_use_the_loaded_maps_language():
    """Check that automatic subtitles appear when the map's spoken language differs from the player's language.
    The game uses zero for the spoken language when there is no scenario or the language is unknown.
    The explicit on and off settings apply regardless of language."""
    game = PlayedLevel()
    probe = Probe(None, game.names.get, lambda mem: game.session)
    probe.mem = game
    world = game.room(0x100)
    game.put(game.names[MAP_GLOBALS], "<I", world)
    for loaded, spoken, language, same in ((1, 8, 8, True), (1, 9, 0, True), (0, 8, 8, False), (1, 1, 2, False)):
        game.put(game.names[SCENARIO], "<I", loaded)
        game.put(game.names[LANGUAGE], "<I", language)
        game.put(world + MAP_LANGUAGE, "<I", spoken)
        for setting, wanted in ((0, not same), (1, True), (2, False)):
            got = {}
            read_without_hands(probe, got, {"subtitles": setting})
            assert (got["same language"], got["subtitles"]) == (same, wanted), got


@check
def a_variant_is_held_to_the_one_that_was_kept():
    """Check which variant settings change and whether the running game uses the saved variant.
    The runner accepts changes to every offered setting or to every setting outside the shared pages
    with all shared settings unchanged.
    Check the saved variant in the same run and in a later run that uses the same saves and settings.json."""
    def variant(engine, change=()):
        raw = bytearray(VARIANT_SIZE)
        struct.pack_into("<i", raw, VARIANT_ENGINE, engine)
        for setting in change:
            kind, offset, *bits = FIELDS[setting]
            if kind == "bit":
                byte, bit = divmod(bits[0], 8)
                raw[offset + byte] ^= 1 << bit
            else:
                raw[offset] ^= 1
        return bytes(raw)

    def reading(what, raw):
        return {"name": "variant %s x" % what, "tick": None, "what": what, "variant": "x",
                "bytes": raw[VARIANT_ENGINE:].hex()}
    for engine, own in OFFERED.items():
        initial = variant(engine)
        values = variant_values(initial)
        every = [s for s in COMMON + own if s in values]
        # (settings of one word: each once, so that no two undo each other)
        assert len(set(FIELDS[s] for s in every)) == len(every), engine
        changed = variant(engine, every)
        begins, kept = reading("begins", initial), reading("kept", changed)
        assert not measurement_faults([begins, kept, reading("plays", changed)])
        lost = measurement_faults([begins, reading("kept", variant(engine, every[:3] + every[4:]))])
        assert len(lost) == 1 and "0x%x" % every[3] in lost[0], lost
        own = [s for s in every if s not in SHARED]       # (the shared pages left alone: all of them or none)
        assert not measurement_faults([begins, reading("kept", variant(engine, own))])
        assert measurement_faults([begins, reading("kept", variant(engine, own[1:]))])
        other = measurement_faults([begins, kept, reading("plays", variant(engine, every[1:]))])
        assert len(other) == 1 and "0x%x" % every[0] in other[0], other
    raw = variant(SLAYER, (0x2, 0x4b))
    for what in ("kept", "plays"):
        assert "a reading before" in measurement_faults([reading(what, raw)])[0]
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        path = os.path.join(d, KEPT_FILE)
        level = PlayedLevel(speed=8).measure()
        keep_profiles(path, level + [reading("kept", raw)], True)
        again = PlayedLevel(speed=8).measure() + [reading("plays", raw)]
        keep_profiles(path, again, False)
        wrong = measurement_faults(again)
        assert again[0]["kept"] == [] and not wrong, wrong
        lost = PlayedLevel(speed=3).measure() + [reading("plays", variant(SLAYER, (0x2,)))]
        keep_profiles(path, lost, False)
        words = measurement_faults(lost)
        assert len(words) == 2 and "speed 3, not 8" in words[0] and "0x4b 0, not 1" in words[1], words
        fresh = PlayedLevel(speed=3).measure()
        keep_profiles(path, fresh, True)
        assert "kept" not in fresh[0] and not measurement_faults(fresh)


@check
def each_stick_layout_assigns_all_four_axes():
    """The walker must use the physical stick and direction at each position in the layout."""
    for layout, names in enumerate(AXES):
        level = PlayedLevel(sticks=layout)
        probe = Probe(None, level.names.get, None)
        probe.mem = level
        axes, _, _ = walking_controls(probe)
        assert set(axes) == {"side", "ahead", "turn", "look"}
        assert [axes[name] for name in names] == [
            ("left", 1, 0), ("left", 0, 1), ("right", 1, 0), ("right", 0, 1)]


@check
def writing_a_variant_bit_preserves_its_neighbors():
    """Check both changes of a shared word and the value read back after an ignored write."""
    game = PlayedLevel()
    field = game.names[MANAGER] + EDITED_VARIANT + FIELDS[0x14][1]
    game.put(field, "<I", 0x80000001)
    writes = []

    def write(at, data):
        assert at == field and len(data) == 4
        writes.append(int.from_bytes(data, "little"))
        if len(writes) < 3:
            game.put(at, "<4B", *data)

    probe = Probe(None, game.names.get, None, put=write)
    probe.done("variant puts 14-1 14-0 14-1")
    probe.look(game, None, 0)
    probe.look(game, None, 1)
    assert probe.results[0]["variant"] == "14-1"
    assert writes == [0x80000003, 0x80000001, 0x80000003], writes
    assert probe.results[0]["puts"] == [[0x14, 1, 0, 1], [0x14, 0, 1, 0], [0x14, 1, 0, 0]]


@check
def a_value_no_menu_offers_is_put_into_the_variant():
    """{variant puts SETTING-VALUE} writes that one setting of the variant under edit and nothing beside it, and says
    what it holds then; a value that did not stay is wrong. The runner's own writing goes into a running program."""
    # One setting kept in a byte, one in a long and one in a word, then a write that does not stay.
    for setting, value, stays in ((0x4b, 2, True), (0x10, 0x12345, True), (0x2c, 700, True), (0x4b, 2, False)):
        level = PlayedLevel()
        manager = level.names[MANAGER]
        level.put(manager + EDITED_VARIANT, "<%dB" % VARIANT_SIZE, *[3] * VARIANT_SIZE)
        put = []

        def write(at, data):
            put.append((at, data))
            if stays:
                level.put(at, "<%dB" % len(data), *data)
        probe = Probe(level.line, level.names.get, lambda mem: level.session, put=write)
        name = probe_name("variant editing [0xb2 5/6]: B saves it {variant puts %x-%x}" % (setting, value))
        for now in range(9):
            if probe.done(name):
                break
            probe.look(level, None, now / 60.0)
        size = {"byte": 1, "word": 2, "long": 4}[FIELDS[setting][0]]
        assert put == [(manager + EDITED_VARIANT + FIELDS[setting][1], value.to_bytes(size, "little"))], put
        assert (probe.results[0]["puts"][0][:2] == [setting, value]
                and bool(measurement_faults(probe.results)) is not stays)
        assert "0x%x at %d, put there by the runner" % (setting, value) in "\n".join(measurement_lines(probe.results))
    game = subprocess.Popen([sys.executable, "-c", "import ctypes, sys; b = ctypes.create_string_buffer(b'before'); "
                             "print(ctypes.addressof(b), flush=True); sys.stdin.readline(); print(b.value.decode())"],
                            stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
    write_memory(game.pid, int(game.stdout.readline()), b"after!")
    assert game.communicate("\n", timeout=30)[0].strip() == "after!"


def read_variant_field_ranges():
    """Read the limits the game enforces when it validates a variant."""
    text = read_source("game_variant_validation.cpp")
    constants = text + "".join(read_source(header) for header in (
        "saved_game_variant_types.h", "game_variant_validation.h", "globals.h"))
    bounds = dict(re.findall(r"\b(_match_engine_\w+|k_variant_\w+)\s*=\s*(0x[0-9a-f]+|\d+)\b", constants))
    number = lambda word: int(bounds.get(word, word), 0)
    body = text[text.index("\nbool game_variant_validate_or_reset("):]
    body = body[:body.index("\n}")]
    # RANGES gives the least and the most value by (game type, the field's place in the variant).
    # ENGINES gives the game types for which the body pins a part of the variant. None stands for every type.
    ranges, engines = {}, {"": None, "ball.": (ODDBALL,), "territories.": (TERRITORIES,), "flag.": (ASSAULT,)}
    pinned = re.findall(r"(?:pin_value\(&|PIN\()variant->((\w+\.)?\w+), (\w+), (\w+)\)", body)
    flags = text[text.index("void flag_settings_verify("):text.index("void king_settings_verify(")]
    of_flag = re.findall(r"pin_value\(&settings->(\w+), (\w+), (\w+)\)", flags)
    assert len(pinned) > 30 and len(of_flag) > 2, (pinned, of_flag)
    places = field_places("game_variant_validation.h", "s_game_variant",
                          [row[0] for row in pinned] + ["flag." + row[0] for row in of_flag] + ["king.mode_parameter"])
    for name, part, least, most in pinned:
        for engine in engines[part] or tuple(OFFERED):
            ranges[engine, places[name]] = number(least), number(most)
    king_limits = re.findall(r"king_settings_verify\(&variant->king, (\w+), (\w+)\)", body)
    assert [(number(mask), number(limit)) for mask, limit in king_limits] == [(0x1f, 0x7fff), (0x7f, 2)]
    # King uses this field for the seconds between hill moves and Juggernaut uses it for speed.
    mode_parameter = places["king.mode_parameter"]
    assert mode_parameter == FIELDS[0x28][1] == FIELDS[0x60][1]
    for engine, (_, limit) in zip((KING, JUGGERNAUT), king_limits):
        ranges[engine, mode_parameter] = 0, number(limit)
    for name, least, most in of_flag:
        for engine in (CTF, ASSAULT):
            ranges[engine, places["flag." + name]] = number(least), number(most)
    return ranges


@check
def every_value_put_into_a_variant_is_one_the_game_keeps():
    """Check that each {variant puts} in a script uses a setting for that game type and a value in range.
    The game calls game_variant_validate_or_reset when it saves and loads a variant.
    An out-of-range value resets the variant to Slayer defaults when the game saves it.
    When loading, the game checks a copy and reports failure without changing the variant it reads."""
    ranges = read_variant_field_ranges()
    settings_without_ranges = [
        (engine, hex(i)) for engine, own in OFFERED.items() for i in COMMON + own
        if FIELDS[i][0] != "bit" and (engine, FIELDS[i][1]) not in ranges]
    assert not settings_without_ranges, settings_without_ranges

    def faults(engine, puts):
        for word in puts.split():
            setting, value = (int(x, 16) for x in word.split("-"))
            field = FIELDS[setting]
            least, most = (0, 1) if field[0] == "bit" else ranges.get((engine, field[1]), (0, -1))
            if setting not in COMMON + OFFERED[engine] + NOT_OFFERED.get(engine, ()) or not least <= value <= most:
                yield word
    assert (list(faults(SLAYER, "57-3 57-4 2b-1 a-0 14-2")) == ["57-4", "2b-1", "14-2"]
            and list(faults(TERRITORIES, "4a-0 4a-8")) == ["4a-0"]
            and (list(faults(ASSAULT, "5f-f 5f-10")), list(faults(CTF, "5f-f"))) == (["5f-10"], ["5f-f"]))
    assert not any(set(own) & set(OFFERED[engine]) for engine, own in NOT_OFFERED.items())
    menu_order = (SLAYER, KING, ODDBALL, JUGGERNAUT, CTF, ASSAULT, TERRITORIES)
    seen = 0
    for path in scripts():
        engine = None
        with open(path) as f:
            for line in f:
                row = re.search(r"\[0x3c (\d)/7\]: A on ", line)
                if row:
                    engine = menu_order[int(row.group(1)) - 1]
                for puts in re.findall(r"\{variant puts ([^}]+)\}", line.split("#", 1)[-1] if line[:1] != "#" else ""):
                    seen += 1
                    bad = list(faults(engine, puts))
                    assert not bad, "%s: engine %s does not keep %s" % (os.path.basename(path), engine, " ".join(bad))
    assert seen > 20, seen


def choose_object_for_place(kind, choices, faults):
    """Return the object tag for this kind of place, or None for an empty place."""
    asked = CHOICES[kind].get(choices[kind - 1]) if kind else None
    if asked is None:
        stands = 0x50       # The map's own object, including the non-vehicle at place 0.
    elif asked == NOTHING:
        stands = None
    else:
        if asked == ANY:
            # Any numbered choice is right. Take the first object that CHOICES lists for the kind.
            asked = next(iter(CHOICES[kind].values()))
        stands = 0x100 + asked
    if "another" in faults and kind == 1:
        stands = 0x51
    if "there" in faults and kind == 2:
        stands = 0x52
    return stands


COLLECTION_SECONDS = 12


def fill_places(game, at, choices, respawn, faults):
    """Put one object of each requested kind in the level and record the waits for empty places."""
    for i in range(8):
        place = at["places"] + i * PLACE_SIZE
        seconds = 20 if i % 2 else 0        # its own delay, or 0 to take the 12 seconds of its collection
        game.put(place + PLACE_SECONDS, "<h", seconds)
        game.put(place + PLACE_KIND, "<b", i)
        game.put(place + PLACE_GROUP, "<4sI", b"chev", 0xe0000006)
        stands = choose_object_for_place(i, choices, faults)
        game.put(at["headers"] + i * HEADER_SIZE + 8, "<I", at["things"] + i * 0x100)
        game.put(at["things"] + i * 0x100, "<I", 0xe0000000 | (stands or 0))
        game.put(at["engine"] + STATES_AT + i * STATE_SIZE, "<i", -1 if stands is None else 0x30000 + i)
        if stands is None:
            wait = respawn_seconds(seconds or COLLECTION_SECONDS, respawn)
            game.waits.append((at["engine"] + STATES_AT + i * STATE_SIZE + 4,
                               wait * 2 if "wait" in faults and wait > 0 else wait))


def make_level_with_places(choices, respawn, faults):
    """Build a level with a place of each kind and an extra place for another game type."""
    game = PlayedLevel()
    at = dict((name, game.room(0x4000)) for name in ("scenario", "places", "engine", "tags", "rules", "data",
                                                     "list", "pool", "headers", "things", "collection", "globals"))
    for name, where in ((SCENARIO, "scenario"), (ENGINE, "engine"), (TAGS, "tags"), (MAP_GLOBALS, "globals"),
                        (OBJECTS, "pool")):
        game.put(game.names[name], "<I", at[where])
    game.put(at["globals"] + RULES_TAG, "<I", 0xe0010005)
    game.put(at["tags"] + 5 * TAG_SIZE + TAG_DATA, "<I", at["rules"])
    game.put(at["tags"] + 6 * TAG_SIZE + TAG_DATA, "<I", at["collection"])
    game.put(at["collection"] + 8, "<h", COLLECTION_SECONDS)
    game.put(at["rules"] + RULES_DATA, "<I", at["data"])
    game.put(at["data"] + RULES_OBJECTS, "<I", at["list"])
    for i in range(RULES_OBJECT_COUNT):
        game.put(at["list"] + i * 8 + 4, "<I", 0xe0000100 + i)
    game.put(at["pool"] + POOL_MAXIMUM, "<I", 16)
    game.put(at["pool"] + POOL_DATA, "<I", at["headers"])
    game.put(game.options + VARIANT_AT + RESPAWN_AT, "<B7B", respawn, *choices)
    game.put(at["scenario"] + PLACES, "<II", 9, at["places"])
    game.waits = []
    # The extra place stays empty with its initial wait of one unless this game uses it.
    place = at["places"] + 8 * PLACE_SIZE
    game.put(place + PLACE_SECONDS, "<h", 20)
    game.put(place + PLACE_KIND, "<b", 1)
    game.put(at["engine"] + STATES_AT + 8 * STATE_SIZE, "<ih", -1, -1 if "used" in faults else 1)
    fill_places(game, at, choices, respawn, faults)
    return game


@check
def the_rules_lists_keep_only_the_tag_numbers():
    """Weapons and both pairs of extras share the map's rules and ignore the group and high tag bits."""
    game = make_level_with_places([0] * 7, 0, ())
    probe = Probe(None, game.names.get, None)
    probe.mem = game
    level = Level(probe)
    at = game.room(24)
    for i, number in enumerate((0x1234, 0xffff, 0)):
        game.put(at + i * 8, "<II", 42, 0xe0000000 | number)
    game.put(level.rules + WEAPONS_LISTED, "<II", 3, at)
    game.put(level.rules + EXTRAS[0], "<I", at)
    game.put(level.rules + EXTRAS[1], "<I", at + 8)
    assert level.listed() == [0x1234, 0xffff, 0]
    collection, entries = probe.tag(6), game.room(32)
    game.put(collection, "<II", 2, entries)
    game.put(entries, "<8xI12xI4x", 0xe0011234, 0xffffffff)
    assert named_things(probe, b"chev", 6) == [0x1234, 0xffff]
    game.put(collection, "<I", 0)
    assert named_things(probe, b"chev", 6) == []
    assert level.extras() == [[0x1234, 0xffff], [0xffff, 0]]
    game.put(game.names[MAP_GLOBALS], "<I", 0)
    missing = Level(probe)
    assert missing.listed() == [] and missing.extras() == [[], []]


class PlaceReading(NamedTuple):
    """The faults and the seconds at which empty places started counting down again."""
    faults: list
    restart_seconds: list


def measure_places(choices, respawn=0, faults=(), comes=None):
    """Run {variant places here} as empty places count down and return its PlaceReading.
    RESPAWN is the value of setting 0x4b. 0 keeps the map's delay, 1 lets nothing return, 2 halves the delay
    and 3 doubles it. FAULTS change the level. "another" puts a different object at the place of kind 1 and "there"
    puts one at the place of kind 2. "wait" doubles the waits, "cut" restarts them halfway, and "used" gives the
    extra place to this game type. COMES is the second at which an object appears at every empty place."""
    game = make_level_with_places(choices, respawn, faults)
    probe = Probe(game.line, game.names.get, lambda mem: game.session)
    name = "variant places here"
    probe.done(name)
    for now in range(4000):
        for where, wait in game.waits:
            # The countdown loses its first second as it starts. A cut restarts it halfway through.
            period = wait // 2 if "cut" in faults else wait
            game.put(where, "<h", wait if wait < 0 else wait - 1 - now // 10 % period)
            if comes and now >= comes * 10:
                game.put(where - 4, "<i", 0x30001)
        probe.look(game, now * 3, now / 10.0)
        if probe.done(name):
            break
    assert is_finished(probe.results[0]), probe.results
    again = sorted(set(round(tick / TICKS) for _, tick in probe.results[0]["again"]))
    return PlaceReading(measurement_faults(probe.results), again)


EMPTY_PLACE_CHOICES = [7, 7, 4, 4, 4, 6, 6]


def the_requested_objects_and_waits_are_accepted():
    """Check the choices for all seven kinds of place under each respawn setting."""
    for choices in ([0] * 7, [1] * 7, [2] * 7, EMPTY_PLACE_CHOICES, [6, 6, 3, 3, 3, 5, 5], [7, 1, 0, 4, 2, 6, 3]):
        for respawn in range(4):
            wrong = measure_places(choices, respawn).faults
            assert not wrong, (choices, respawn, wrong)


def a_wrong_vehicle_is_reported():
    """Check that a different vehicle at the first place is the only fault reported."""
    wrong = measure_places([1] * 7, 0, ("another",)).faults
    assert len(wrong) == 1 and wrong[0].startswith("places 1, ") and "1 not as asked" in wrong[0], wrong


def a_vehicle_in_an_empty_place_is_reported():
    """Check that the fault names kind 2 when a place of that kind holds a vehicle despite its setting."""
    wrong = measure_places(EMPTY_PLACE_CHOICES, 2, ("there",)).faults
    assert len(wrong) == 1 and wrong[0].startswith("places 2, "), wrong


def the_extra_place_counts_only_when_this_game_uses_it():
    """Check that the extra place must hold the requested vehicle once it belongs to this game."""
    wrong = measure_places([1] * 7, 1, ("used",)).faults
    assert len(wrong) == 1 and wrong[0].startswith("places 1, ") and "1 not as asked" in wrong[0], wrong


def a_doubled_wait_is_reported():
    """Check that doubling the requested waits produces one respawn fault."""
    wrong = measure_places(EMPTY_PLACE_CHOICES, 3, ("wait",)).faults
    assert len(wrong) == 1 and wrong[0].startswith("respawn, "), wrong


def a_return_near_the_requested_time_is_accepted():
    """Check that eight seconds is close enough to both half waits (10 and 6) and that respawn can be off."""
    assert not measure_places(EMPTY_PLACE_CHOICES, 2, comes=8).faults
    assert not measure_places(EMPTY_PLACE_CHOICES, 1).faults


def a_return_at_the_wrong_time_is_reported():
    """Check that the fault gives the arrival time for a late, early or disabled respawn."""
    for respawn, comes in ((2, 16), (0, 8), (1, 8)):
        wrong = measure_places(EMPTY_PLACE_CHOICES, respawn, comes=comes).faults
        assert len(wrong) == 1 and wrong[0].startswith("respawn, ") and " came, after %.1f" % comes in wrong[0], wrong


def an_empty_place_restarts_its_wait_when_it_runs_out():
    """Check when each countdown begins again if there is nothing to place."""
    for respawn, again in ((0, [12, 20]), (1, []), (2, [6, 10]), (3, [24, 40])):
        reading = measure_places(EMPTY_PLACE_CHOICES, respawn)
        assert not reading.faults and reading.restart_seconds == again, (respawn, reading.restart_seconds)


def an_early_restart_is_reported():
    """Check that the fault names both waits that began again too soon."""
    wrong = measure_places(EMPTY_PLACE_CHOICES, 2, ("cut",)).faults
    assert len(wrong) == 1 and " began again, after 3.0, " in wrong[0] and " 5.0 s" in wrong[0], wrong


def a_long_wait_is_judged_by_the_time_left():
    """Check the remaining time on the level's first countdown when the full wait is too long to observe."""
    for asks, seen, tick, right in ((250, 246, 160, True), (165, 158, 244, True), (100, 99, 204, True),
                                    (500, 246, 160, False), (125, 246, 160, False), (30, 1, 160, False),
                                    (-1, -1, 160, True), (-1, 120, 160, False)):
        assert wait_right(asks, seen, tick) == right, (asks, seen, tick)


def a_long_countdown_uses_real_seconds():
    """Check that a fast level clock cannot shorten the wait for a long countdown."""
    game = make_level_with_places(EMPTY_PLACE_CHOICES, 0, ())
    probe = Probe(None, game.names.get, None)
    probe.mem, probe.tick = game, 0
    places = [SavedPlace(index=0, kind=1, seconds=200, stands=None, wait=199)]
    with replaced(map_places=lambda probe: places):
        reading = watch_map_places(probe)
        next(reading)                               # (the wait for the level to fill its places)
        waiting = next(reading)
        probe.tick, probe.now = 300 * TICKS, 149
        assert not waiting()
        probe.now = 150
        assert waiting()


def a_reading_waits_until_the_level_has_filled_its_places():
    """Check that a reading asked for in a level's first instant begins two seconds into the game."""
    game = make_level_with_places([1] * 7, 0, ())
    probe = Probe(None, game.names.get, None)
    probe.mem = game
    read_at = []
    with replaced(map_places=lambda probe: read_at.append(probe.tick) or []):
        reading = watch_map_places(probe)
        filled = next(reading)
        for probe.tick in (None, 6, PLACES_FILLED - 1):
            assert not filled(), probe.tick
        probe.tick = PLACES_FILLED
        assert filled() and not read_at
        assert next(reading, None) is None and read_at == [PLACES_FILLED]


@check
def every_place_holds_what_its_setting_asks():
    """Check the objects at the level's places and the respawn times of empty places."""
    the_requested_objects_and_waits_are_accepted()
    a_wrong_vehicle_is_reported()
    a_long_countdown_uses_real_seconds()
    a_reading_waits_until_the_level_has_filled_its_places()
    a_vehicle_in_an_empty_place_is_reported()
    the_extra_place_counts_only_when_this_game_uses_it()
    a_doubled_wait_is_reported()
    a_return_near_the_requested_time_is_accepted()
    a_return_at_the_wrong_time_is_reported()
    an_empty_place_restarts_its_wait_when_it_runs_out()
    an_early_restart_is_reported()
    a_long_wait_is_judged_by_the_time_left()
