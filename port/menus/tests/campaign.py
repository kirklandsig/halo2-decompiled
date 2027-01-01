"""These checks play the runner's {campaign ...} steps (measures/campaign.py) on made-up levels.
Each step must accept what the game should do and report what it should not.

Start with a_campaigns_steps_are_held_to_its_saves for saves, reverts, restarts and resumes. The others check
subtitles, the skipped scene, the checkpoint and the levels that a profile opens.
PlayedGame needs a lobby variant to build its memory. The campaign steps ignore that variant.
"""
import re
import zlib

from measures.campaign import (
    CUTSCENE_GLOBALS, FURTHEST_LEVEL, LEVELS, LEVEL_CRC, LEVEL_ID, LEVEL_SIZE, LINE_AT, SCENE_AT,
    TEXT_DRAW_STATE, campaign_state, campaign_step, spoken_lines)
from measures.game import CAMPAIGN, SLAYER, STATE_AT
from measures.layout import (
    DIFFICULTY, LANGUAGE, MAP_GLOBALS, MAP_LANGUAGE, MAP_NAME, PROFILE, STORE, STORE_SAVED, STORE_TIME)
from measures.probe import Probe, probe_name
from measures.profile import LANGUAGE_COUNT, SUBTITLES_AT
from measures.words import measurement_faults
from runner.screens import POOL_DATA, POOL_HIGH_WATER
from runner.session import PLAYER_SLOTS, SLOT_COUNT, SLOT_FLAGS, SLOT_SIGNED_IN, SLOT_SIZE
from runner.source_numbers import source_in_numbers
from tests.common import check, hold_places, place_read, read_source, replaced
from tests.made_up import PlayedGame, walking_sticks


# Stop a stalled test even if the checkpoint measurement misses its own deadline.
CHECKPOINT_TEST_TIMEOUT = 400.0  # seconds of simulated time


def make_campaign_probe(game, tick, pad_line=None):
    """Attach a probe to the simulated game at tick and optionally collect its gamepad commands."""
    probe = Probe(None, game.names.get, lambda mem: None)
    probe.mem, probe.tick = game, tick
    if pad_line is not None:
        probe.pad_line = pad_line
    return probe


def make_game_with_profiles():
    """Return a game with room for a profile in every player slot."""
    game = PlayedGame(SLAYER, {})
    game.names[PLAYER_SLOTS] = game.SIZE
    game.raw += bytes(SLOT_COUNT * SLOT_SIZE)
    return game


def install_scene(game):
    """Point the game's cutscene global at a free part of PlayedGame's memory and return the scene's address."""
    scene = 0x180
    game.names[CUTSCENE_GLOBALS] = 0x118
    game.put(game.names[CUTSCENE_GLOBALS], "<I", scene)
    return scene


def read_subtitle_color(drawing):
    """Read the subtitle RGB values from the game source and darken them as text_set_color does."""
    code = read_source(drawing)
    color = [float(x)
             for x in re.findall(r"= (0\.\d+|1\.0)f;\s*\w+\.green = (0\.\d+)f;\s*\w+\.blue = (1\.0)f;", code)[0]]
    layout = read_source("text_layout.cpp")
    max_brightness = float(re.search(r"#define k_maximum_text_brightness (0\.\d+)f", layout).group(1))
    assert min(color) > max_brightness
    return [x * max_brightness / min(color) for x in color]


@check
def a_scenes_lines_are_held_to_the_profiles():
    """Check that {campaign subtitles} accepts drawing every spoken line when wanted and none when unwanted.
    Check that it reports the opposite drawing in each case.
    One signed in player who wants them is enough. The automatic choice goes by the languages.
    The subtitle's color is read from the game's source, and the offsets of the scene's fields are held to it."""
    drawing, controls = "cutscene_draw.cpp", "player_control_gamepad_input.cpp"
    color = read_subtitle_color(drawing)
    line = re.search(r"s_cutscene_subtitle \*subtitle = &(g_cutscene_globals->\w+);",
                     source_in_numbers(drawing)).group(1)
    assert place_read(drawing, line, "s_cutscene_globals") == LINE_AT, line
    playing = re.search(r"g_cutscene_globals && (g_cutscene_globals->\w+)",
                        source_in_numbers(controls)).group(1)
    assert place_read(controls, playing, "s_cutscene_globals") == SCENE_AT, playing

    # Text records start with font, flags, style and alignment, followed by alpha and RGB.
    # Keep the subtitle font (9) and centered alignment (2) independent of the reader under test.
    subtitle = (9, 1, -1, 2, 1.0, *color)
    ordinary = (2, 0, 0, 0, 1.0, 1.0, 1.0, 1.0)

    DEFAULT, ON, OFF, SIGNED_OUT = 0, 1, 2, None

    def subtitle_faults(choices, drawn, language=0, spoken=0, lines=(5, 6, 7)):
        """Return the faults reported when the scene draws or hides subtitles for these profile choices."""
        game = make_game_with_profiles()
        scene = install_scene(game)
        slots = game.names[PLAYER_SLOTS]
        # (these addresses are free places in PlayedGame's memory, not the game's own)
        map_globals = 0xd4
        game.names.update({LANGUAGE: 0x110, MAP_GLOBALS: 0x114, TEXT_DRAW_STATE: 0x120})
        game.put(game.names[LANGUAGE], "<I", language)
        game.put(game.names[MAP_GLOBALS], "<I", map_globals)
        game.put(map_globals + MAP_LANGUAGE, "<I", spoken)
        for pad, choice in enumerate(choices):
            if choice is not SIGNED_OUT:
                game.put(slots + pad * SLOT_SIZE + SLOT_FLAGS, "<I", SLOT_SIGNED_IN)
            game.put(slots + pad * SLOT_SIZE + PROFILE + SUBTITLES_AT, "<B", choice or DEFAULT)
        probe = make_campaign_probe(game, 0)
        # Sample ten times a second. Each line gets up to 30 samples, starting with six silent ones.
        for look, _ in enumerate(spoken_lines(probe, "")):
            probe.now = look / 10.0
            line_number, sample = divmod(look, 30)
            spoken_now = lines[line_number % len(lines)] if lines and sample >= 6 else 0
            game.put(scene + LINE_AT, "<I", spoken_now)
            record = subtitle if drawn and spoken_now else ordinary
            game.put(game.names[TEXT_DRAW_STATE], "<4i4f", *record)
        return measurement_faults(probe.results)
    # LANGUAGES are the game's and the spoken one. A spoken one that is not in the list counts as 0 (spoken_language).
    for choices, wants, languages in (
            ((DEFAULT,), False, (0, 0)), ((ON,), True, (0, 0)), ((DEFAULT, ON), True, (0, 0)),
            ((OFF,), False, (3, 0)), ((DEFAULT,), True, (3, 0)), ((DEFAULT, SIGNED_OUT, OFF), False, (3, 3)),
            ((OFF, SIGNED_OUT, SIGNED_OUT, ON), True, (0, 0)), ((DEFAULT,), False, (0, LANGUAGE_COUNT))):
        wrong = subtitle_faults(choices, wants, *languages)
        assert not wrong, (choices, languages, wrong)
        assert subtitle_faults(choices, not wants, *languages), (choices, languages)
    assert subtitle_faults((DEFAULT,), False, lines=())


def make_campaign_level():
    """Return a game on campaign map A and the address of its empty save area."""
    game = PlayedGame(SLAYER, {})
    game.names[STORE] = game.SIZE
    game.raw += bytes(STORE_TIME + 4)  # The last field campaign_state reads is the four-byte save tick.
    game.put(game.OPTIONS + STATE_AT, "<I", CAMPAIGN)
    game.put(game.OPTIONS + MAP_NAME, "<4s", b"a")
    return game, game.names[STORE]


@check
def a_campaigns_steps_are_held_to_its_saves():
    """Check where a revert, restart or resume puts the player, with and without a save in this level."""
    # Import after test.py registers the checks in file order.
    from tests.things_carried import failed_measurement_names

    def failed_checks(steps):
        """Run the campaign steps and return the names of the checks that fail.
        Each step gives the request, current tick, save tick or None, and level name."""
        game, store = make_campaign_level()
        game.put(game.OPTIONS + DIFFICULTY, "<h", 2)
        probe = make_campaign_probe(game, None)
        for what, tick, save, level in steps:
            game.put(game.OPTIONS + MAP_NAME, "<4s", level.encode())
            game.put(store + STORE_SAVED, "<B", save is not None)
            game.put(store + STORE_TIME, "<i", 1 if save is None else save)      # (the level before left its own there)
            probe.tick = tick
            for wait in campaign_step(probe, what):
                assert wait(), (what, tick, save)
        return failed_measurement_names(probe.results)

    assert failed_checks([("plays 2", 5, None, "a"), ("saved", 400, None, "a"), ("reverted", 60, None, "a"),
                          ("restarted", 40, None, "a")]) == []
    assert failed_checks([("saved", 400, 200, "a"), ("reverted", 230, 200, "a"), ("resumed", 260, 200, "a")]) == []
    assert failed_checks([("saved", 400, None, "a"), ("resumed", 450, 420, "a"), ("saved", 700, 420, "a"),
                          ("reverted", 440, 420, "a")]) == []
    assert failed_checks([("plays 1", 5, None, "a")]) == ["difficulty"]
    assert failed_checks([("plays 1", 5, None, "a"), ("saved", 400, 200, "a"),
                          ("reverted", 230, 230, "a")]) == ["difficulty", "reverted"]

    # BEFORE and AFTER are (tick, save tick). The clock must be less than 900 ticks (30 seconds) past the return point.
    for step, before, after in (
            ("reverted", (400, 200), (60, None)),     # lost the save
            ("reverted", (400, 200), (1300, 200)),    # too late for the save at 200
            ("reverted", (400, None), (1000, None)),  # too late for a restart from tick 0
            ("reverted", (400, 200), (230, 230)),     # replaced the save
            ("resumed", (400, 200), (450, 400)),      # used the pause tick instead of the existing save
            ("resumed", (400, None), (60, None)),     # no new save at the pause
            ("resumed", (400, None), (700, 600)),     # saved more than 90 ticks after the pause
            ("resumed", (400, 200), (1300, 200))):    # too late for the save at 200
        assert failed_checks([("saved", *before, "a"), (step, *after, "a")]) == [step], (step, before, after)
    assert failed_checks([("saved", 400, 200, "a"), ("resumed", 230, 200, "b")]) == ["resumed"]
    assert failed_checks([("saved", 400, 200, "a"), ("restarted", 1000, None, "a")]) == ["restarted"]
    # Five ticks after the walk, remember where to resume. Play another game and check the return.
    # Each level is what campaign_state returns: (the map, the difficulty, whether it has a save, the save's tick).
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
    left = [("saved", 400, 200, "a"), ("plays 2", 50, None, "b")]
    assert failed_checks(left + [("resumed", 230, 200, "a")]) == []
    assert failed_checks(left + [("resumed", 230, 200, "b")]) == ["resumed"]


def advance_campaign_clock(probe):
    """Advance both simulated clocks by a tenth of a second at 30 game ticks per second."""
    probe.now += 0.1
    probe.tick += 3


@check
def a_scene_is_skipped_when_the_clock_goes_back_or_the_level_changes():
    """Check that {campaign skips} accepts a level change or a scene that ends with a clock reset after A.
    A scene that ignores every tap, a scene that ends by itself and a missing scene must all fail."""
    first_tick_after_skip = 2

    def skips(takes=0, ends=None, next_level=False, scene=True):
        """Return whether {campaign skips} finds nothing wrong.
        The scene goes away at tap number TAKES of A (0: at none), or by itself after tick ENDS. With NEXT_LEVEL the tap
        brings another level instead. SCENE is whether a scene runs at all."""
        game, store = make_campaign_level()
        playing = install_scene(game) + SCENE_AT
        game.put(playing, "<B", scene)
        game.put(store + STORE_SAVED, "<B", 1)
        pressed = []
        skipped = False
        probe = make_campaign_probe(game, 1100, pressed.append)
        probe.kept["map"] = campaign_state(game, game.names.get)[LEVEL_CRC]
        for wait in campaign_step(probe, "skips"):
            while not wait():
                advance_campaign_clock(probe)
                if not skipped and takes and len(pressed) == takes:
                    skipped = True
                    if next_level:
                        game.put(game.OPTIONS + MAP_NAME, "<4s", b"b")
                    else:
                        game.put(playing, "<B", 0)
                    probe.tick = first_tick_after_skip
                if ends and probe.tick > ends:
                    game.put(playing, "<B", 0)
        assert set(pressed) <= {"tap a-button"}, pressed
        if skipped and not next_level:
            assert probe.tick > first_tick_after_skip, "the clock must advance after the skip"
        return not measurement_faults(probe.results)
    assert skips(takes=1) and skips(takes=4) and skips(takes=3, next_level=True)
    assert not skips() and not skips(ends=3000) and not skips(scene=False)


@check
def a_checkpoint_is_the_levels_own_new_save():
    """Check that {campaign checkpoint} finds a new save as the player walks.
    An old save, a save from a future tick and a missing save must all fail."""

    def walks(made=None, before=None, scene=None):
        """Return (whether {campaign checkpoint} finds nothing wrong, the save tick it keeps).
        MADE is (the tick at which the level saves, the tick it writes into the save). BEFORE is the tick of a save that
        is there already, SCENE that of the last save as the opening scene was skipped."""
        game, store = make_campaign_level()
        game.put(store + STORE_SAVED, "<B", before is not None)
        game.put(store + STORE_TIME, "<i", before or 0)
        lines = []
        probe = make_campaign_probe(game, 1000, lines.append)
        if scene is not None:
            probe.kept["scene"] = zlib.crc32(b"a"), scene
        for wait in campaign_step(probe, "checkpoint"):
            while not wait():
                advance_campaign_clock(probe)
                assert probe.now < CHECKPOINT_TEST_TIMEOUT
                if made and probe.tick >= made[0]:
                    game.put(store + STORE_SAVED, "<B", 1)
                    game.put(store + STORE_TIME, "<i", made[1])
        assert lines[-2:] == ["stick left 0 0", "stick right 0 0"], lines[-2:]
        assert probe.kept["left"]["save_tick"] == probe.kept["save_tick"]
        return not measurement_faults(probe.results), probe.kept["save_tick"]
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
    hold_places(headers,
                [("offsetof(s_player_profile, furthest_levels)", FURTHEST_LEVEL),
                 ("offsetof(s_level_datum, map_id)", LEVEL_ID), ("sizeof(s_level_datum)", LEVEL_SIZE)])

    pad = 1

    def opens(count):
        game = make_game_with_profiles()
        pool, data = 0x120, 0x200
        game.names[LEVELS] = 0x110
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
        furthest = game.names[PLAYER_SLOTS] + pad * SLOT_SIZE + PROFILE + FURTHEST_LEVEL
        return put, measurement_faults(probe.results), furthest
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


@check
def unreadable_campaign_at_the_deadline():
    """A timed out measurement reports failure and remembers no level."""
    from measures.campaign import level_plays, level_past_its_save
    from unittest.mock import patch
    with patch("measures.campaign.campaign_state", return_value=None):
        for measure in (level_past_its_save, level_plays):
            probe = Probe(None, {}.get, None)
            probe.tick = 10
            step = measure(probe, "0")
            ready = next(step)
            probe.now = 201
            assert ready()
            for ready in step:
                assert ready()
            assert not probe.kept and not probe.results[0]["said"][0][-1]
