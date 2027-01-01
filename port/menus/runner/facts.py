"""Read game variants, team assignments, game options and the finish countdown for the watch and the run table.
Start with read_facts for the running game or read_builtins for the variants in the saved game cache. read_fonts counts
the text styles with a font index.
facts_words and builtins_words format the readings. finish_lines reports each countdown."""
import json
import struct

from runner.memory import read_block, read_word, signed
from runner.screens import MANAGER, SCREEN_ID, WINDOWS
from runner.session import (
    MANAGER_INITIALIZED, MANAGER_SESSION, PLAYER_SLOTS, SESSION_LIVE, SESSION_MANAGER, SESSION_STATE, SLOT_COUNT,
    SLOT_FLAGS, SLOT_SIGNED_IN, SLOT_SIZE, read_session_players, session_players_words)

# tests/readings.py checks the variant, player slot, countdown and saved game cache offsets against the source.
# The game's time globals (include/main/globals.h): whether a level runs, and its ticks from 0
TIME_GLOBALS = "g_game_time_globals"
TIME_ACTIVE, TIME_TICK = 0x0, 0x8
# Read the engine number and three flag bits of the session's game variant (s_game_variant, game_variant_validation.h).
# Engine 0 is inactive. The game types use 1 to 4 and 7 to 9.
# The pause list offers a change of teams only when bit 6 and one of the others are set
# (mp_pause_game_can_change_teams). Every type's default clears bits 5 and 6 (variant_defaults_initialize).
# Settings 0xd and 0x16 control those bits respectively. The menus offer only 0x16.
SESSION_VARIANT = 0x4db0
VARIANT_ENGINE, VARIANT_FLAGS = 0x44, 0x48
VARIANT_BITS = ((0, "teams"), (5, "no-team entry"), (6, "team changes"))
VARIANT_BIT_MASK = sum(1 << bit for bit, _ in VARIANT_BITS)
# The editing screens work on c_window_manager::edited_variant, a copy of the chosen variant or a new one's defaults.
# The lobby's game options use the session variant instead (variant_settings_get_variant).
EDITED_VARIANT = 0xf08
# a variant's editing screen, one of its categories, a setting's values
EDIT_SCREENS = (0xb2, 0xdd, 0xdf)
SLOT_TEAM, SLOT_HANDICAP = 0x1fc, 0x200                 # in a player slot: its side and its handicap, 0 to 3
# The finish countdown in the game options (s_current_game): its flag and the ticks left.
# game_finish_countdown_start sets it to 7 s when the last round ends, or when too few sides still have players
# (game_engine_check_round_survivors)
GAME_OPTIONS = "g_current_game"
FINISH_FLAG, FINISH_TICKS = 0x1128, 0x112c
# The lobby's game options (0xde) and the variant category screen (0xdd) list one row per setting.
# An empty or missing category gets one blank row. A row can have no tag.
# When a row refers to a tag by index, the first long in the tag's data gives the setting number
# (c_variant_category_options_list::attach_items).
OPTION_SCREENS = (0xdd, 0xde)
OPTION_CATEGORY, OPTION_LIST = 0xc9c, 0xca0
OPTION_LIST_COUNT, OPTION_LIST_REFS, OPTION_ROWS_MAX = 0x8, 0xc, 32
OPTION_REF_SIZE, OPTION_REF_INDEX = 8, 4
TAGS = "g_tag_instances"
TAG_SIZE, TAG_DATA = 0x10, 0x8
# The built-in files of the saved game cache (s_saved_game_storage_cache): their count, and for each its type and its
# variant
SAVED_CACHE = "g_saved_game_storage_cache"
BUILTIN_COUNT, BUILTIN_FILES, BUILTIN_SIZE, BUILTIN_DATA, BUILTIN_MAX = 0x0, 0x4, 0x1e4, 0x4, 101

# The font of each text style (include/menus_and_screens/text/font_loading.h): a number, or NO_FONT where the game's list of fonts has none for it
FONT_TABLE, TEXT_STYLES, NO_FONT = "g_font_index_table", 11, -2


def read_level(mem, base):
    """The time globals' reading: (active, tick), or None before the game has made them (its pointer still null) or when
    memory cannot be read."""
    ptr = read_word(mem, base)
    if not ptr:
        return None
    active = read_word(mem, ptr + TIME_ACTIVE, 1)
    tick = read_word(mem, ptr + TIME_TICK)
    if active is None or tick is None:
        return None
    return bool(active), signed(tick)


def variant_bits(flags):
    """The three team bits of a variant's flags (VARIANT_BITS) as a number."""
    return flags & VARIANT_BIT_MASK


def bits_words(bits):
    """A variant's team bits in words ('none' when none is set)."""
    on = [what for bit, what in VARIANT_BITS if bits & (1 << bit)]
    return " + ".join(on) if on else "none"


def read_option_rows(mem, screen, tags):
    """Return (category, setting indices) in screen order.
    Return None for the whole list if it is unavailable or a row's tag index cannot be read.
    Keep the row with None for its setting if the index is 0xffffffff or the tag data cannot be read."""
    category = read_word(mem, screen + OPTION_CATEGORY)
    refs_list = read_word(mem, screen + OPTION_LIST)
    if category is None or not refs_list or tags is None:
        return None
    count = read_word(mem, refs_list + OPTION_LIST_COUNT)
    refs = read_word(mem, refs_list + OPTION_LIST_REFS)
    table = read_word(mem, tags)
    if count is None or not refs or not table or not 0 < signed(count) <= OPTION_ROWS_MAX:
        return None
    rows = []
    for i in range(count):
        index = read_word(mem, refs + i * OPTION_REF_SIZE + OPTION_REF_INDEX)
        if index is None:
            return None
        if index == 0xffffffff:
            rows.append(None)
            continue
        data = read_word(mem, table + (index & 0xffff) * TAG_SIZE + TAG_DATA)
        setting = read_word(mem, data) if data else None
        rows.append(None if setting is None else signed(setting))
    return signed(category), rows


def read_facts(mem, addrs):
    """Return a dictionary of variants, players, game options, the level tick and the finish countdown.
    Missing readings have the value None. ADDRS maps each global's name to its address,
    or to None when the image lacks that global."""
    variant, session_players = session_facts(mem, addrs.get(SESSION_MANAGER))
    options, edited = screen_facts(mem, addrs)
    game = addrs.get(GAME_OPTIONS) and read_word(mem, addrs[GAME_OPTIONS])
    flag, left = (read_word(mem, game + FINISH_FLAG, 1), read_word(mem, game + FINISH_TICKS)) if game else (None, None)
    level = read_level(mem, addrs[TIME_GLOBALS]) if addrs.get(TIME_GLOBALS) is not None else None
    return {
        "variant": variant,                                 # the session variant's [engine, team bits]
        "edited variant": edited if variant is None else None,  # [engine, team bits] when no session variant is available
        "session players": session_players,                    # read_session_players
        "players": slot_facts(mem, addrs.get(PLAYER_SLOTS)),    # [team, handicap] or None per local slot
        "finish": None if flag is None or left is None else [flag, signed(left)],  # [flag, ticks left]
        "tick": level and level[1],
        "options": options}              # a screen of game options: [window, category, [setting indices]]


def read_variant(mem, at):
    """[the engine, the team bits] of the variant at AT, or None."""
    engine, flags = read_word(mem, at + VARIANT_ENGINE), read_word(mem, at + VARIANT_FLAGS)
    return None if engine is None or flags is None else [signed(engine), variant_bits(flags)]


def session_facts(mem, manager):
    """(the variant, the players) of the session that is live, or None for each."""
    session = (manager is not None and read_word(mem, manager + MANAGER_INITIALIZED, 1)
               and read_word(mem, manager + MANAGER_SESSION))
    if not session or signed(read_word(mem, session + SESSION_STATE)) not in SESSION_LIVE:
        return None, None
    return read_variant(mem, session + SESSION_VARIANT), read_session_players(mem, session)


def slot_facts(mem, slots):
    """Return a list with [team, handicap] for each signed-in player slot.
    A slot has None if nobody is signed in or its team or handicap cannot be read.
    Return None for the whole list if the slot address is missing or any slot's flags cannot be read."""
    players = []
    for slot in range(slots, slots + SLOT_COUNT * SLOT_SIZE, SLOT_SIZE) if slots is not None else ():
        flags = read_word(mem, slot + SLOT_FLAGS)
        if flags is None:
            return None
        team, handicap = read_word(mem, slot + SLOT_TEAM), read_word(mem, slot + SLOT_HANDICAP)
        players.append([signed(team), signed(handicap)] if flags & SLOT_SIGNED_IN and None not in (team, handicap)
                       else None)
    return players or None


def screen_facts(mem, addrs):
    """Return the rows of the first options screen found on top in a window and the edited variant
    if an editing screen was found up to and including that window."""
    manager, options, editing = addrs.get(MANAGER), None, False
    for window, off in WINDOWS if manager is not None else ():
        screen = read_word(mem, manager + off)
        number = screen and read_word(mem, screen + SCREEN_ID)
        editing = editing or number in EDIT_SCREENS
        if number in OPTION_SCREENS:
            rows = read_option_rows(mem, screen, addrs.get(TAGS))
            options = rows and [window, rows[0], rows[1]]
            break
    return options, read_variant(mem, manager + EDITED_VARIANT) if editing else None


def facts_key(facts):
    """Return the key the watch uses to detect changes. Ignore the level tick.
    For the finish countdown, compare only its flag and whether it has reached zero."""
    finish = facts.get("finish")
    return (json.dumps(facts.get("variant")), json.dumps(facts.get("players")), json.dumps(facts.get("options")),
            None if finish is None else (finish[0], finish[1] == 0),
            json.dumps(facts.get("session players"), sort_keys=True), json.dumps(facts.get("edited variant")))


def read_fonts(mem, addrs):
    """Count the text styles with a font index, or return None when the memory cannot be read.
    Zero means every slot is empty, so the game cannot draw menu text.
    A missing font list, an empty list or another call to fonts_initialize can leave all the slots empty."""
    raw = read_block(mem, addrs.get(FONT_TABLE), 4 * TEXT_STYLES)
    return None if raw is None else sum(font != NO_FONT for font in struct.unpack("<%di" % TEXT_STYLES, raw))


def read_builtins(mem, addrs):
    """The saved game cache's built-in variants: [[file type, engine, team bits], ...] in the cache's order (profiles,
    file type 0, left out), or None before the cache exists or when the memory cannot be read."""
    cache_at = addrs.get(SAVED_CACHE)
    cache = read_word(mem, cache_at) if cache_at is not None else None
    if not cache:
        return None
    count = read_word(mem, cache + BUILTIN_COUNT)
    if count is None or not 0 <= signed(count) <= BUILTIN_MAX:
        return None
    out = []
    for i in range(count):
        entry = cache + BUILTIN_FILES + i * BUILTIN_SIZE
        kind = read_word(mem, entry)
        variant = read_variant(mem, entry + BUILTIN_DATA)
        if kind is None or variant is None:
            return None
        if kind:
            out.append([signed(kind), *variant])
    return out


def builtins_words(builtins):
    """The built-in variants in counts: how many of each engine, and the places (1 for the first of its engine, in the
    cache's order) of those with each team bit set."""
    if not builtins:
        return "none read"
    by_engine = {}
    for kind, engine, bits in builtins:
        by_engine.setdefault(engine, []).append(bits)
    parts = []
    for engine in sorted(by_engine):
        bits = by_engine[engine]
        marks = []
        for bit, what in VARIANT_BITS:
            places = [str(i + 1) for i, b in enumerate(bits) if b & (1 << bit)]
            marks.append("%s %s" % (what, ",".join(places) if places else "none"))
        parts.append("engine %d: %d (%s)" % (engine, len(bits), "; ".join(marks)))
    return "%d built-in variants; %s" % (len(builtins), "; ".join(parts))


def finish_lines(facts):
    """Report when each finish countdown first appears and whether it reaches zero,
    switches off early or is still on at the last reading.
    Only a later reading with the flag on and zero ticks left counts as reaching zero.
    FACTS is a run's list of [second, reading] rows, each reading a dictionary from read_facts.
    Return one line of text for each countdown."""
    out, on = [], None
    reported_zero = False
    for at, f in facts:
        finish = f.get("finish")
        if finish is None:
            continue
        if finish[0] and on is None:
            on = (at, f.get("tick"), finish[1])
            reported_zero = False
        elif finish[0] and finish[1] == 0 and not reported_zero:
            out.append("finish countdown: on at %.1f s (tick %s, %d ticks left), ran out at %.1f s (tick %s): "
                       "%.1f s" % (on[0], on[1], on[2], at, f.get("tick"), at - on[0]))
            reported_zero = True
        elif not finish[0]:
            if on is not None and not reported_zero:
                out.append("finish countdown: on at %.1f s (tick %s, %d ticks left), off again at %.1f s" % (
                    on[0], on[1], on[2], at))
            on = None
    if on is not None and not reported_zero:
        out.append("finish countdown: on at %.1f s (tick %s, %d ticks left), still on at the last reading" % on)
    return out


def facts_words(row):
    """One facts reading in words for the table."""
    second, facts = row[0], row[1]
    words = []
    v = facts.get("variant")
    words.append("lobby variant %s" % ("-" if v is None else "engine %d, %s" % (v[0], bits_words(v[1]))))
    e = facts.get("edited variant")
    if e is not None:
        words.append("variant under edit engine %d, %s" % (e[0], bits_words(e[1])))
    players = facts.get("players")
    if players is not None:
        words.append("players (team/handicap) %s" % " ".join(
            "-" if p is None else "%d/%d" % (p[0], p[1]) for p in players))
    if facts.get("session players"):
        words.append("session players %s" % session_players_words(facts["session players"]))
    finish = facts.get("finish")
    if finish is not None and finish[0]:
        words.append("finish countdown on, %d ticks left" % finish[1])
    if facts.get("tick") is not None:
        words.append("tick %d" % facts["tick"])
    options = facts.get("options")
    if options:
        words.append("game options in window %s, category 0x%x, rows' settings %s" % (
            options[0], options[1], " ".join("-" if s is None else "0x%x" % s for s in options[2])))
    return "%.1f: %s" % (second, "; ".join(words))
