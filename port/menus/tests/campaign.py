"""The steps of the campaign against made-up levels.

Start with the subtitle check for player preferences and the save checks for level changes.
PlayedGame needs a lobby variant to build its memory. The campaign steps ignore that variant.
"""
import os
import re
import zlib

from measures.campaign import (
    FURTHEST_LEVEL, LEVELS, LEVEL_ID, LEVEL_SIZE, LINE, LINE_AT, SCENE_AT, TEXT, campaign_state, campaign_step,
    spoken_lines)
from measures.game import CAMPAIGN, SLAYER, STATE_AT
from measures.layout import (
    DIFFICULTY, LANGUAGE, MAP_GLOBALS, MAP_LANGUAGE, MAP_NAME, PROFILE, STORE, STORE_SAVED, STORE_TIME)
from measures.probe import Probe, probe_name
from measures.profile import LANGUAGE_COUNT, SUBTITLES_AT
from measures.words import measurement_faults
from runner import ROOT
from runner.screens import POOL_DATA, POOL_HIGH_WATER
from runner.session import PLAYER_SLOTS, SLOT_FLAGS, SLOT_SIGNED_IN, SLOT_SIZE
from runner.source_numbers import source_in_numbers
from tests.common import check, hold_places, place_read, read_file, replaced
from tests.made_up import PlayedGame, walking_sticks


@check
def a_scenes_lines_are_held_to_the_profiles():
    """{campaign subtitles} on a made-up scene: lines are spoken, and drawn or not; one signed in player who wants them
    is enough, and the automatic choice goes by the languages."""
    code = read_file(os.path.join(ROOT, "src", "cutscene_draw.cpp"))
    colour = [float(x)
              for x in re.findall(r"= (0\.\d+|1\.0)f;\s*\w+\.green = (0\.\d+)f;\s*\w+\.blue = (1\.0)f;", code)[0]]
    most = float(re.search(r"#define k_maximum_text_brightness (0\.\d+)f",
                           read_file(os.path.join(ROOT, "src", "text_layout.cpp"))).group(1))
    assert min(colour) > most       # (then text_set_color darkens it to that)
    colour = [x * most / min(colour) for x in colour]
    drawing, controls = "src/cutscene_draw.cpp", "src/player_control_gamepad_input.cpp"
    line = re.search(r"s_cutscene_subtitle \*subtitle = &(g_cutscene_globals->\w+);",
                     source_in_numbers(drawing)).group(1)
    assert place_read(drawing, line, "s_cutscene_globals") == LINE_AT, line
    playing = re.search(r"g_cutscene_globals && (g_cutscene_globals->\w+)",
                        source_in_numbers(controls)).group(1)
    assert place_read(controls, playing, "s_cutscene_globals") == SCENE_AT, playing

    # Text records start with font, flags, style and alignment, followed by alpha and RGB.
    subtitle = (9, 1, -1, 2, 1.0, *colour)
    ordinary = (2, 0, 0, 0, 1.0, 1.0, 1.0, 1.0)

    DEFAULT, ON, OFF, SIGNED_OUT = 0, 1, 2, None

    def said(choices, drawn, language=0, spoken=0, lines=(5, 6, 7)):
        game = PlayedGame(SLAYER, {})
        map_globals, line = 0xd4, 0x180
        game.raw += bytes(4 * SLOT_SIZE)
        slots = game.SIZE
        game.names.update({PLAYER_SLOTS: slots, LANGUAGE: 0x110, MAP_GLOBALS: 0x114, LINE: 0x118, TEXT: 0x120})
        game.put(game.names[LANGUAGE], "<I", language)
        game.put(game.names[MAP_GLOBALS], "<I", map_globals)
        game.put(map_globals + MAP_LANGUAGE, "<I", spoken)
        game.put(game.names[LINE], "<I", line)
        for pad, choice in enumerate(choices):
            if choice is not SIGNED_OUT:
                game.put(slots + pad * SLOT_SIZE + SLOT_FLAGS, "<I", SLOT_SIGNED_IN)
            game.put(slots + pad * SLOT_SIZE + PROFILE + SUBTITLES_AT, "<B", choice or DEFAULT)
        probe = Probe(None, game.names.get, lambda mem: None)
        probe.mem, probe.tick, probe.now = game, 0, 0.0
        for look, _ in enumerate(spoken_lines(probe, "")):
            probe.now = look / 10.0
            spoken_now = lines[look // 30 % len(lines)] if lines and look % 30 > 5 else 0
            game.put(line + LINE_AT, "<I", spoken_now)
            record = subtitle if drawn and spoken_now else ordinary
            game.put(game.names[TEXT], "<4i4f", *record)
        return measurement_faults(probe.results)
    for choices, wants, languages in (
            ((DEFAULT,), False, (0, 0)), ((ON,), True, (0, 0)), ((DEFAULT, ON), True, (0, 0)),
            ((OFF,), False, (3, 0)), ((DEFAULT,), True, (3, 0)), ((DEFAULT, SIGNED_OUT, OFF), False, (3, 3)),
            ((OFF, SIGNED_OUT, SIGNED_OUT, ON), True, (0, 0)), ((DEFAULT,), False, (0, LANGUAGE_COUNT))):
        wrong = said(choices, wants, *languages)
        assert not wrong, (choices, languages, wrong)
        assert said(choices, not wants, *languages), (choices, languages)
    assert said((DEFAULT,), False, lines=())


def make_campaign_level():
    """Return a game on campaign map A and the address of its empty save area."""
    game = PlayedGame(SLAYER, {})
    game.names[STORE] = game.SIZE
    game.raw += bytes(0x3000)
    game.put(game.OPTIONS + STATE_AT, "<I", CAMPAIGN)
    game.put(game.OPTIONS + MAP_NAME, "<4s", b"a")
    return game, game.names[STORE]


@check
def a_campaigns_steps_are_held_to_its_saves():
    """{campaign ...} on a made-up level: back to the last save, the level again, and a level that was left, with a save
    of the level's own and without one; each is right where the source puts the game, and wrong elsewhere."""

    def said(steps):
        """Run the campaign steps and return the names of the checks that fail.
        Each step gives the request, current tick, save tick or None, and level name."""
        game, store = make_campaign_level()
        game.put(game.OPTIONS + DIFFICULTY, "<h", 2)
        probe = Probe(None, game.names.get, lambda mem: None)
        probe.mem, probe.now = game, 0.0
        for what, tick, save, level in steps:
            game.put(game.OPTIONS + MAP_NAME, "<4s", level.encode())
            game.put(store + STORE_SAVED, "<B", save is not None)
            game.put(store + STORE_TIME, "<i", 1 if save is None else save)      # (the level before left its own there)
            probe.tick = tick
            for wait in campaign_step(probe, what):
                assert wait(), (what, tick, save)
        return [v[0] for r in probe.results for v in r["said"] if not v[3]]
    assert said([("plays 2", 5, None, "a"), ("saved", 400, None, "a"), ("reverted", 60, None, "a"),
                 ("restarted", 40, None, "a")]) == []
    assert said([("saved", 400, 200, "a"), ("reverted", 230, 200, "a"), ("resumed", 260, 200, "a")]) == []
    assert said([("saved", 400, None, "a"), ("resumed", 450, 420, "a"), ("saved", 700, 420, "a"),
                 ("reverted", 440, 420, "a")]) == []
    assert said([("plays 1", 5, None, "a")]) == ["difficulty"]
    for before, after in (((400, 200), (60, None)), ((400, 200), (1300, 200)), ((400, None), (1000, None)),
                          ((400, 200), (230, 230))):
        assert said([("saved",) + before + ("a",), ("reverted",) + after + ("a",)]) == ["reverted"], (before, after)
    for before, after in (((400, 200), (450, 400)), ((400, None), (60, None)), ((400, None), (700, 600)),
                          ((400, 200), (1300, 200))):
        assert said([("saved",) + before + ("a",), ("resumed",) + after + ("a",)]) == ["resumed"], (before, after)
    assert said([("saved", 400, 200, "a"), ("resumed", 230, 200, "b")]) == ["resumed"]
    assert said([("saved", 400, 200, "a"), ("restarted", 1000, None, "a")]) == ["restarted"]
    # After a walk, leave the map for another game and resume at the tick when the walk ended.
    probe = Probe(lambda line: None, None, None)
    with replaced(feet=walking_sticks, campaign_state=lambda mem, address: mem):
        for step, level, ticks in (("walk", (1, 2, False, 0), (100, 100, 160, 165)),
                                   ("plays 2", (2, 2, False, 0), (5, 5)),
                                   ("resumed", (1, 2, True, 165), (170, 170))):
            probe.done("campaign " + step)
            for tick in ticks:
                probe.look(level, tick, 0)
            assert not probe.active, step
    assert probe.kept["left"]["tick"] == 165 and not measurement_faults(probe.results)
    # another game played in between is not the one that was left
    assert said([("saved", 400, 200, "a"), ("plays 2", 50, None, "b"), ("resumed", 230, 200, "a")]) == []
    assert said([("saved", 400, 200, "a"), ("plays 2", 50, None, "b"), ("resumed", 230, 200, "b")]) == ["resumed"]


@check
def a_scene_is_skipped_when_the_clock_goes_back_or_the_level_changes():
    """{campaign skips} on a made-up level: A leaves the scene out (the clock goes back) or brings
    the next level; a scene that takes no A, one that plays to its end, and a level without one are named."""

    def skips(takes=0, ends=None, next_level=False, scene=True):
        game, store = make_campaign_level()
        line = 0x180
        game.names[LINE] = 0x118
        game.put(game.names[LINE], "<I", line)
        game.put(line + SCENE_AT, "<B", scene)
        game.put(store + STORE_SAVED, "<B", 1)
        pressed = []
        probe = Probe(None, game.names.get, lambda mem: None)
        probe.mem, probe.now, probe.tick, probe.pad_line = game, 0.0, 1100, pressed.append
        probe.kept["map"] = campaign_state(game, game.names.get)[0]
        for wait in campaign_step(probe, "skips"):
            while not wait():
                probe.now += 0.1
                probe.tick += 3
                if takes and len(pressed) == takes:
                    pressed.append("")
                    if next_level:
                        game.put(game.OPTIONS + MAP_NAME, "<4s", b"b")
                    else:
                        game.put(line + SCENE_AT, "<B", 0)
                    probe.tick = 2
                if ends and probe.tick > ends:
                    game.put(line + SCENE_AT, "<B", 0)
        assert set(pressed) <= {"tap a-button", ""}, pressed
        return not measurement_faults(probe.results)
    assert skips(takes=1) and skips(takes=4) and skips(takes=3, next_level=True)
    assert not skips() and not skips(ends=3000) and not skips(scene=False)


@check
def a_checkpoint_is_the_levels_own_new_save():
    """{campaign checkpoint} on a made-up level: the player walks until the level makes a save of its own; the one that
    was there before, one with a tick the level has not reached and none at all are not it."""

    def walks(made=None, before=None, most=400.0, scene=None):
        game, store = make_campaign_level()
        game.put(store + STORE_SAVED, "<B", before is not None)
        game.put(store + STORE_TIME, "<i", before or 0)
        lines = []
        probe = Probe(None, game.names.get, lambda mem: None)
        probe.mem, probe.now, probe.tick, probe.pad_line = game, 0.0, 1000, lines.append
        if scene is not None:
            probe.kept["scene"] = zlib.crc32(b"a"), scene
        for wait in campaign_step(probe, "checkpoint"):
            while not wait():
                probe.now += 0.1
                probe.tick += 3
                assert probe.now < most
                if made and probe.tick >= made[0]:
                    game.put(store + STORE_SAVED, "<B", 1)
                    game.put(store + STORE_TIME, "<i", made[1])
        assert lines[-2:] == ["stick left 0 0", "stick right 0 0"], lines[-2:]
        assert probe.kept["left"]["save"] == probe.kept["save"]
        return not measurement_faults(probe.results), probe.kept["save"]
    with replaced(feet=walking_sticks):
        assert walks((1600, 1590)) == (True, 1590) and walks((1600, 1590), before=200) == (True, 1590)
        assert walks() == (False, 0) and walks(before=200) == (False, 200)
        assert not walks((1600, 90000))[0]
        # (a save made between the scene skip and this step counts, the one there at the skip does not)
        assert walks(before=990, scene=30) == (True, 990) and walks(before=30, scene=30) == (False, 30)


@check
def the_later_levels_open_for_a_profile():
    """{campaign opens N} writes the level before the Nth as the last one completed on the first difficulty into the
    profile at the step's gamepad, and nothing else. It writes nothing, and says so, for an N below 2 or above the number
    of levels. The offsets of both fields and a level's size are held to the game's headers. An "opens" or "plays" without
    its number, a "plays" with a difficulty the game does not have and a "skips" with a number ask for no measurement."""
    headers = ("player_profile_storage.h", "level_definitions.h")
    hold_places([os.path.join(ROOT, "include", name) for name in headers],
                [("offsetof(s_player_profile, furthest_levels)", FURTHEST_LEVEL),
                 ("offsetof(s_level_datum, map_id)", LEVEL_ID), ("sizeof(s_level_datum)", LEVEL_SIZE)])

    pad = 1

    def opens(count):
        game = PlayedGame(SLAYER, {})
        game.raw += bytes(4 * SLOT_SIZE)
        pool, data = 0x120, 0x200
        game.names.update({PLAYER_SLOTS: game.SIZE, LEVELS: 0x110})
        game.put(game.names[LEVELS], "<I", pool)
        game.put(pool + POOL_DATA, "<I", data)
        game.put(pool + POOL_HIGH_WATER, "<I", 4)
        for i, level in enumerate((1, 101, 105, 109)):
            game.put(data + i * LEVEL_SIZE + LEVEL_ID, "<I", level)
        put = []

        def write(at, raw):
            put.append((at, raw))
            game.put(at, "<4s", raw)
        probe = Probe(None, game.names.get, lambda mem: None, pad=pad, put=write)
        probe.mem = game
        for wait in campaign_step(probe, "opens %s" % count):
            assert wait()
        return put, measurement_faults(probe.results), game.SIZE + pad * SLOT_SIZE + PROFILE + FURTHEST_LEVEL
    for count, level in ((2, 1), (3, 101), (4, 105)):
        put, wrong, furthest = opens(count)
        assert put == [(furthest, level.to_bytes(4, "little"))] and not wrong, (count, put, wrong)
    for count in (0, 1, 5):
        put, wrong, _ = opens(count)
        assert not put and wrong, (count, put, wrong)
    for words, asks in (("opens 10", True), ("opens", False), ("plays 3", True), ("plays 4", False), ("plays", False),
                        ("skips", True), ("skips 1", False)):
        name = "campaign " + words
        assert probe_name("a step {%s}" % name) == (name if asks else None), name
