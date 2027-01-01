"""The campaign steps of the menu tests check difficulty, subtitles, scene skips and checkpoints.
They compare the level before and after a restart, revert or resume and check the game clock on return."""
import math
import struct
import zlib

from measures.game import CAMPAIGN, STATE_AT
from measures.layout import (
    DIFFICULTY, LANGUAGE, MAP_NAME, PROFILE, PROFILE_SIZE, STORE, STORE_SAVED, STORE_TIME, TICKS)
from measures.profile import read_profile, spoken_language, want_subtitles
from measures.walking import explore, feet
from runner.facts import GAME_OPTIONS
from runner.memory import read_block, read_word
from runner.screens import POOL_DATA, POOL_HIGH_WATER
from runner.session import PLAYER_SLOTS, SLOT_COUNT, SLOT_FLAGS, SLOT_SIGNED_IN, SLOT_SIZE

# SCENE_AT and LINE_AT locate the playing flag and subtitle handle in g_cutscene_globals.
# g_text_draw_state holds the current settings for drawing text.
CUTSCENE_GLOBALS, SCENE_AT, LINE_AT = "g_cutscene_globals", 0x5, 0x18
TEXT_DRAW_STATE, TEXT_SIZE = "g_text_draw_state", 0x20
SUBTITLE_FONT, CENTERED = 9, 2
COLOR_TOLERANCE = 0.02
# the levels of the campaign in their order (s_level_datum), and the furthest one a profile has finished on the first
# difficulty, from the profile's start
LEVELS, LEVEL_SIZE, LEVEL_ID, FURTHEST_LEVEL = "g_level_campaign_handles", 0x8, 0x4, 0xec
MIN_SUBTITLE_LINES, MIN_SUBTITLE_SAMPLES = 3, 40
SUBTITLE_TIMEOUT_SECONDS = 120
SKIP_TIMEOUT_SECONDS = 230
CHECKPOINT_TIMEOUT_SECONDS = 220
LEVEL_TIMEOUT_SECONDS = 200
# The color of a subtitle as it is drawn. For this color, text_set_color scales the three components
# until the smallest is 0.68.
LINE_COLOR = tuple(x * 0.68 / 0.76078433 for x in (0.76078433, 0.92941177, 1.0))

# Fields of the tuple returned by campaign_state.
LEVEL_CRC, LEVEL_DIFFICULTY, HAS_SAVE, SAVE_TICK = range(4)


def campaign_state(mem, address):
    """Return (level, difficulty, has_save, save_tick) for the current campaign.
    The level is the CRC32 of up to 64 bytes of the map path.
    Return None outside a campaign or if a required field cannot be read.
    The save tick is meaningful only when has_save is true.
    This flag means the game has selected a checkpoint. Its write may still be in progress or may have failed."""
    options, store = read_word(mem, address(GAME_OPTIONS)), address(STORE)
    if not options or read_word(mem, options + STATE_AT) != CAMPAIGN:
        return None
    name, difficulty = read_block(mem, options + MAP_NAME, 64), read_block(mem, options + DIFFICULTY, 2)
    saved, at = read_block(mem, store and store + STORE_SAVED, 1), read_block(mem, store and store + STORE_TIME, 4)
    if None in (name, difficulty, saved, at):
        return None
    level = zlib.crc32(name.split(b"\0")[0])
    return level, struct.unpack("<h", difficulty)[0], bool(saved[0]), struct.unpack("<i", at)[0]


def saved_at(state):
    """The tick of the level's last save, 0 without one."""
    return state[SAVE_TICK] if state[HAS_SAVE] else 0


def remember(kept, state, tick):
    """Keep the level and its current tick for later comparisons. Without a save, save_tick is zero."""
    kept.update(map=state[LEVEL_CRC], difficulty=state[LEVEL_DIFFICULTY], tick=tick,
                has_save=state[HAS_SAVE], save_tick=saved_at(state))


def remember_left(kept, state, tick):
    """Save a snapshot for resume even if another level changes the current campaign state."""
    remember(kept, state, tick)
    kept["left"] = dict(kept)


def spoken_lines(probe, _):
    """{campaign subtitles} checks the drawing of subtitles against the signed-in players' settings.
    One player choosing On (1) is enough. Default (0) requests subtitles when the languages differ."""
    asked = []
    for pad in range(SLOT_COUNT):
        raw = read_block(probe.mem, probe.at(PLAYER_SLOTS) + pad * SLOT_SIZE, PROFILE + PROFILE_SIZE)
        if raw and raw[SLOT_FLAGS] & SLOT_SIGNED_IN:
            asked.append(read_profile(raw[PROFILE:])["subtitles"])
    language = read_word(probe.mem, probe.at(LANGUAGE))
    wanted = want_subtitles(asked, language == spoken_language(probe))
    lines, drawn, deadline = {}, 0, probe.now + SUBTITLE_TIMEOUT_SECONDS
    while probe.now < deadline and (len(lines) < MIN_SUBTITLE_LINES or sum(lines.values()) < MIN_SUBTITLE_SAMPLES):
        yield lambda: True
        line = read_word(probe.mem, (read_word(probe.mem, probe.at(CUTSCENE_GLOBALS)) or 0) + LINE_AT)
        if line:
            lines[line] = lines.get(line, 0) + 1
            raw = read_block(probe.mem, probe.at(TEXT_DRAW_STATE), TEXT_SIZE)
            # Identify a subtitle by its font, centered alignment and color (cutscene_draw_subtitle).
            font, _, _, alignment = struct.unpack_from("<4i", raw)
            color = struct.unpack_from("<4f", raw, 16)[1:]
            if (font, alignment) == (SUBTITLE_FONT, CENTERED) and math.dist(color, LINE_COLOR) < COLOR_TOLERANCE:
                drawn += 1
    looks = sum(lines.values())
    probe.said([("subtitles", "the profiles' setting at %s: %s" %
                              (" and ".join(map(str, asked)), "shown" if wanted else "not shown"),
                 "%d lines spoken, drawn in %d of %d looks" % (len(lines), drawn, looks),
                 bool(lines) and (drawn > looks // 2 if wanted else drawn == 0))])


def scene_skipped(probe, _):
    """{campaign skips} taps A during the opening scene. Count a map change as a skip. On the same map,
    require a scene followed by a scene-free reading and a tick below the starting tick during the check.
    The game can refuse the revert while the next map is pending (main_start_player_revert)."""
    kept, began, least = probe.kept, probe.tick, probe.tick
    deadline, quiet, ran = probe.now + SKIP_TIMEOUT_SECONDS, None, False

    def another():
        state = campaign_state(probe.mem, probe.at)
        return state is not None and state[LEVEL_CRC] != kept.get("map")

    def scene():
        raw = read_block(probe.mem, (read_word(probe.mem, probe.at(CUTSCENE_GLOBALS)) or 0) + SCENE_AT, 1)
        return bool(raw and raw[0])

    # Allow three seconds without a scene before treating it as over. Poll faster during that interval.
    while not another() and probe.now < deadline and (quiet is None or probe.now < quiet + 3):
        if scene():
            ran, quiet = True, None
            probe.pad_line("tap a-button")
        elif quiet is None:
            quiet = probe.now
        yield lambda at=probe.now: another() or probe.now > at + (2 if quiet is None else 0.2)
        least = min(least, probe.tick if probe.tick is not None else least)
    gone, state = another(), campaign_state(probe.mem, probe.at)
    # (the save {campaign checkpoint} counts from)
    kept["scene"] = (state[LEVEL_CRC], saved_at(state)) if state else None
    probe.said([("the opening scene", "A goes past it", "asked from tick %s; %s, at tick %s" % (
        began, "another level runs" if gone else "no scene ran" if not ran else "the scene still runs" if quiet is None
        else "the same level goes on without it", probe.tick), gone or ran and quiet is not None and least < began)])


def checkpoint_made(probe, _):
    """{campaign checkpoint} walks until the level makes a new save.
    A save made between the scene skip and this step also counts."""
    kept, state = probe.kept, campaign_state(probe.mem, probe.at)
    first = saved_at(state) if state else 0
    deadline, scene = probe.now + CHECKPOINT_TIMEOUT_SECONDS, kept.pop("scene", None)
    if state and scene and scene[0] == state[LEVEL_CRC]:
        first = scene[1]                    # (the level may have made its save since its opening scene)
    kept.update(map=state and state[LEVEL_CRC], difficulty=state and state[LEVEL_DIFFICULTY])

    def made():
        now = campaign_state(probe.mem, probe.at)
        return (now is not None and probe.tick is not None and now[HAS_SAVE]
                and now[SAVE_TICK] != first and now[SAVE_TICK] <= probe.tick)
    yield from explore(probe, made, deadline)
    state = campaign_state(probe.mem, probe.at)
    if state is None:
        probe.said([("a checkpoint", "the level saves by itself", "no level runs", False)])
        return
    remember_left(kept, state, probe.tick)
    probe.said([("a checkpoint", "the level saves by itself",
                 "a save at tick %d, before it %s" % (state[SAVE_TICK], "one at %d" % first if first else "none")
                 if made() else "none in %.0f s" % (CHECKPOINT_TIMEOUT_SECONDS - (deadline - probe.now)),
                 made())])


def level_runs(probe):
    """Wait for a readable campaign state and game tick, or time out after 200 seconds.
    Return the deadline so the caller can use the remaining time."""
    deadline = probe.now + LEVEL_TIMEOUT_SECONDS
    yield lambda: campaign_state(probe.mem, probe.at) is not None and probe.tick is not None or probe.now > deadline
    return deadline


def level_plays(probe, difficulty):
    """{campaign plays N}: a level runs at difficulty N (0 to 3), and is remembered."""
    yield from level_runs(probe)
    state = campaign_state(probe.mem, probe.at)
    if state is None or probe.tick is None:
        return probe.said([("difficulty", difficulty, "no level runs", False)])
    remember(probe.kept, state, probe.tick)
    played = str(state[LEVEL_DIFFICULTY])
    probe.said([("difficulty", difficulty, played, played == difficulty)])


def level_walked(probe, _):
    """{campaign walk}: the player walks for a while, and where the level stands is remembered."""
    yield from level_runs(probe)
    stick = feet(probe)[0]["ahead"][0]
    probe.pad_line("stick %s 0 1" % stick)
    yield probe.ticks(60)
    probe.pad_line("stick %s 0 0" % stick)
    yield probe.ticks(5)
    remember_left(probe.kept, campaign_state(probe.mem, probe.at), probe.tick)
    probe.said([("a walk", "the time goes on", "tick %d" % probe.tick, True)])


def level_past_its_save(probe, _):
    """{campaign saved} waits until more than five game seconds past the last checkpoint or, without one,
    the start of the level. Use the level deadline and record the campaign state and tick."""
    wait_ticks = 5 * TICKS
    deadline = yield from level_runs(probe)
    yield lambda: probe.now > deadline or (probe.tick is not None and (state := campaign_state(probe.mem, probe.at))
                                            and probe.tick > saved_at(state) + wait_ticks)
    state = campaign_state(probe.mem, probe.at)
    if state is None or probe.tick is None:
        return probe.said([("the time", "five seconds past the last save", "no level runs", False)])
    remember_left(probe.kept, state, probe.tick)
    probe.said([("the time", "five seconds past the last save",
                 "tick %d, %s" % (probe.tick, "a save at %d" % state[SAVE_TICK] if state[HAS_SAVE]
                                  else "no save yet in this level"),
                 probe.tick > saved_at(state) + wait_ticks)])


def level_goes_back(probe, what):
    """{campaign reverted}: the level stands at its last save again; {campaign restarted}: it began again; {campaign
    resumed}: the level that was left goes on from what was kept."""
    yield lambda: probe.tick is not None and campaign_state(probe.mem, probe.at) is not None
    state, tick = campaign_state(probe.mem, probe.at), probe.tick
    # (another game may have been played since)
    kept = probe.kept.get("left", probe.kept) if what == "resumed" else probe.kept
    same = state[LEVEL_CRC] == kept.get("map") and state[LEVEL_DIFFICULTY] == kept.get("difficulty")
    had_save = kept.get("has_save")
    shows = "tick %d, %s, %s level and difficulty; before it tick %s and %s" % (
        tick, "a save at %d" % state[SAVE_TICK] if state[HAS_SAVE] else "no save", "the same" if same else "ANOTHER",
        kept.get("tick"), "a save at %s" % kept.get("save_tick") if had_save else "no save")
    # A revert without a save restarts the level. A resume uses the last save or, without one,
    # the tick at which the game paused. Loading the profile makes a new save at that point.
    # Allow 30 seconds of play after returning and up to 3 seconds for the pause to take effect.
    room, slack = 30 * TICKS, 3 * TICKS
    if what == "restarted":
        wants, right = "the level from its beginning", tick < room
    elif what == "reverted":
        wants = "the level as its last save has it" if had_save else "no save yet: the level from its beginning"
        back = kept.get("save_tick", 0) if had_save else 0
        right = back <= tick < back + room and (not had_save or state[SAVE_TICK] == back)
    else:
        wants = "the level as its last save has it" if had_save else "no save yet: the level as it was left"
        back = kept.get("save_tick", 0) if had_save else kept.get("tick", 0)
        right = (state[HAS_SAVE] and back <= state[SAVE_TICK] <= back + (0 if had_save else slack)
                 and state[SAVE_TICK] <= tick < state[SAVE_TICK] + room)
    probe.said([(what, wants, shows, same and right)])


def levels_opened(probe, count):
    """{campaign opens N}: write the level before the Nth into the profile of the player at the step's gamepad, as the last one
    completed on the first difficulty, and hold what is read back there to that. The solo list offers at least the first N
    if the game recognizes that level and the player is signed in with a profile file.
    Progress on other difficulties or profiles can open more levels.
    N goes from 2 to the number of levels. No menu can do that: a player gets there by playing."""
    yield lambda: True
    levels, count = read_word(probe.mem, probe.at(LEVELS)), int(count)
    data, level_count = read_word(probe.mem, levels + POOL_DATA), read_word(probe.mem, levels + POOL_HIGH_WATER)
    ids = [read_word(probe.mem, data + i * LEVEL_SIZE + LEVEL_ID) for i in range(level_count)]
    furthest = probe.at(PLAYER_SLOTS) + probe.pad * SLOT_SIZE + PROFILE + FURTHEST_LEVEL
    wanted = ids[count - 2] if 2 <= count <= level_count else None
    if wanted is not None:
        probe.put(furthest, struct.pack("<I", wanted))
    now = read_word(probe.mem, furthest)
    probe.said([("the levels", "%d of them open, by the runner's hand" % count,
                 "%d of %d" % (ids.index(now) + 2 if now in ids else 1, level_count),
                 wanted is not None and now == wanted)])


# the steps of the campaign, by the word after {campaign
CAMPAIGN_STEPS = {"opens": levels_opened, "skips": scene_skipped, "subtitles": spoken_lines,
                  "checkpoint": checkpoint_made, "plays": level_plays, "walk": level_walked,
                  "saved": level_past_its_save,
                  "reverted": lambda probe, _: level_goes_back(probe, "reverted"),
                  "resumed": lambda probe, _: level_goes_back(probe, "resumed"),
                  "restarted": lambda probe, _: level_goes_back(probe, "restarted")}


def campaign_step(probe, asked):
    """The measurement {campaign ASKED} asks for."""
    what, _, which = asked.partition(" ")
    yield from CAMPAIGN_STEPS[what](probe, which)
