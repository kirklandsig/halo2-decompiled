"""Check how the runner identifies menu screens and reads the game's memory.

The source checks cover screen names, button order, record layouts and game rules.
Other checks cover symbol lookup and the names that Windows games use from run.py.
Start with the_row_with_the_focus_from_a_stand_in_memory for menu selection
or facts_from_a_stand_in_memory for a session and its report.
"""
import os
import re
import shutil
import subprocess
import tempfile
from types import SimpleNamespace
from unittest.mock import patch

import run
from runner import ROOT
from runner.facts import (
    BUILTIN_COUNT, BUILTIN_DATA, BUILTIN_FILES, BUILTIN_MAX, BUILTIN_SIZE, EDITED_VARIANT, EDIT_SCREENS,
    FINISH_FLAG, FINISH_TICKS, GAME_OPTIONS, OPTION_CATEGORY, OPTION_LIST, OPTION_LIST_COUNT, OPTION_LIST_REFS,
    FONT_TABLE, NO_FONT, OPTION_REF_INDEX, OPTION_REF_SIZE, SAVED_CACHE, SESSION_VARIANT, SLOT_HANDICAP, SLOT_TEAM,
    TAGS, TAG_DATA, TAG_SIZE, TEXT_STYLES, TIME_ACTIVE, TIME_GLOBALS, TIME_TICK, VARIANT_BITS, VARIANT_BIT_MASK,
    VARIANT_ENGINE, VARIANT_FLAGS, builtins_words, facts_key, facts_words, finish_lines, read_builtins, read_facts,
    read_fonts)
from runner.gamepads import (
    ANALOG_FRAMES, BUTTON_FRAMES, INPUT, INPUT_PADS, INPUT_STATES, INPUT_STATE_SIZE, READ_BUTTONS, dpad_moves,
    read_counts)
from runner.linux_program import symbol_address
from runner.path_faults import path_faults
from runner.processes import end_game
from runner.screen_names import screen_names
from runner.screens import (
    DIALOG_ID, ITEM_DATUM, LIST_DATA, MANAGER, NO_DATUM, POOL_BITMAP, POOL_DATA, POOL_HIGH_WATER, POOL_MAXIMUM,
    POOL_SIZE, SCREEN_ID, WIDGET_CHILD, WIDGET_NEXT, WIDGET_PARENT, WIDGET_TYPE, WINDOWS, WINDOW_FOCUS, read_focus)
from runner.scripts import expected_screen
from runner.session import (
    MANAGER_INITIALIZED, MANAGER_SESSION, MANAGER_STATE, PLAYER_RECORD_ASKED, PLAYER_RECORD_COUNT,
    PLAYER_RECORD_MEMBER, PLAYER_RECORD_SET, PLAYER_RECORD_SIZE, PLAYER_RECORD_SLOT, PLAYER_SLOTS,
    PROPERTIES_HANDICAP, PROPERTIES_TEAM, SESSION_COUNTDOWN, SESSION_HOST_MEMBER, SESSION_LEADER_MEMBER,
    SESSION_MANAGER, SESSION_MEMBERS, SESSION_OWN_MEMBER, SESSION_PLAYERS, SESSION_PLAYER_MASK,
    SESSION_PLAYER_RECORDS, SESSION_STATE, SLOT_FLAGS, SLOT_OWNER, SLOT_PROFILE, SLOT_SESSION_USER, SLOT_SIGNED_IN,
    SLOT_SIZE, guard_words, read_session, session_players_words, session_start)
from runner.source_numbers import named_numbers, source_in_numbers
from runner.watch import Watch
from runner.windows_program import WindowsProgram
from tests.common import (
    PLAY, Skip, build_stand_in, check, hold_places, place_read, read_file, read_source, scratch_root,
    scripts, variant_setting_fields, written)
from tests.made_up import FakeMemory
from tests.script_links import source_function
from winplay.image import IMAGE_BASE


@check
def screen_names_from_source():
    names = screen_names()
    want = {6: "c_main_menu_screen", 9: "c_press_start_screen", 0x13: "c_settings_screen",
            0x1e: "c_4way_signin_screen", 7: "c_dialog_choice_screen", 8: "c_dialog_ok_screen",
            0xa7: "c_virtual_keyboard_screen"}
    # the profile settings screens on c_profile_setting_screen (a base that passes the id on), the emblem screens' ids
    # from emblem_screen_id(emblem_part), and the controller settings' pages
    want.update({0x32: "c_player_color_screen", 0x34: "c_player_model_screen", 0x31: "c_player_emblem_screen",
                 0xe9: "c_player_emblem_screen", 0x29: "c_thumbstick_settings_screen", 0x28: "c_button_settings_screen",
                 0x2a: "c_look_sensitivity_settings_screen", 0x2b: "c_invert_look_settings_screen",
                 0x2c: "c_auto_level_settings_screen", 0xb7: "c_vibration_settings_screen",
                 0x19: "c_squad_privacy_screen", 0xce: "c_custom_game_maps_screen",
                 0xcf: "c_variant_game_engine_type_screen",
                 0xeb: "c_thumbstick_settings_screen", 0xea: "c_button_settings_screen"})
    for sid, name in want.items():
        assert name in names.get(sid, "").split("/"), "0x%x: %s" % (sid, names.get(sid))
    # a mode passed where the screen id is not (the playlist and emblem screens' constructors take a mode fourth) names
    # no screen
    for sid in (0, 1, 2):
        assert sid not in names, "0x%x: %s" % (sid, names[sid])
    for path in scripts():
        for s in PLAY.read_script(path)[0]:
            e = expected_screen(s["note"])
            if e not in (None, "any"):
                assert e in names, "%s line %d names screen 0x%x, which no source file builds" % (
                    os.path.basename(path), s["line"], e)


@check
def a_screens_number_may_have_a_name():
    """A made-up source that names its screens' numbers, by enumerators and macros of its own and of a header: each is
    found as a plain number is. A name with two numbers names no screen."""
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        source, headers = os.path.join(d, "src"), os.path.join(d, "include")
        os.mkdir(source), os.mkdir(headers)
        written(os.path.join(headers, "made_up.h"), """
enum e_screen
{
	_screen_first = 0x40,	/* 0x99, */
	_screen_second,
	_screen_last = _screen_second + 0xf
};
#if GAME_BUILD
#define k_screen_either 0x60
#else
#define k_screen_either 0x61
#endif
""")
        text = '#include "made_up.h"\n#define k_screen_own (_screen_first | 2)\n'
        for name, number, body in (("first", "_screen_first", ""),
                                   ("second", "_screen_second", "\tset_screen_id(k_screen_own);\n"),
                                   ("last", "_screen_last", ""), ("plain", "0x44", ""),
                                   ("either", "k_screen_either", ""), ("unknown", "_screen_nowhere", "")):
            text += "\nc_%s::c_%s(long channel) :\n\tc_ui_screen(%s, channel)\n{\n%s}\n" % (name, name, number, body)
        written(os.path.join(source, "made_up.cpp"), text)
        names = screen_names(d)
        assert names == {0x40: "c_first", 0x41: "c_second", 0x42: "c_second", 0x50: "c_last", 0x44: "c_plain"}, names


MEMBERS = {"0": "priority_dialog_window", "1.4": "dialog_windows[4]", "1.0": "dialog_windows[0]", "2": "keyboard_window",
           "3.4": "submenu_windows[4]", "3.0": "submenu_windows[0]", "4": "online_menu_window", "5.4": "menu_windows[4]",
           "5.3": "menu_windows[3]", "5.2": "menu_windows[2]", "5.1": "menu_windows[1]",
           "5.0": "menu_windows[0]", "other": "background_window"}


@check
def window_offsets_in_the_consoles_layout():
    """Each window's place, a screen's and a dialog's number, the gamepads' states, and what the row in focus is read
    from."""
    hold_places(["window_channels.h", "dialog_screens.h", "input_gamepads.h", "data_array.h", "screen_widgets.h"],
                [("offsetof(c_window_manager, %s) + offsetof(c_channel_window, current)" % MEMBERS[window], off)
                 for window, off in WINDOWS] +
                [("offsetof(c_ui_screen, screen_id)", SCREEN_ID), ("offsetof(c_dialog_screen, dialog_id)", DIALOG_ID),
                 ("offsetof(s_input_globals, gamepad_states)", INPUT_STATES),
                 ("sizeof(s_input_controller_sample)", INPUT_STATE_SIZE),
                 ("offsetof(s_input_controller_sample, analog_button_frames_down)", ANALOG_FRAMES),
                 ("offsetof(s_input_controller_sample, button_frames_down)", BUTTON_FRAMES),
                 ("offsetof(c_channel_window, focus) - offsetof(c_channel_window, current)", WINDOW_FOCUS),
                 ("offsetof(c_ui_widget, type)", WIDGET_TYPE), ("offsetof(c_ui_widget, parent)", WIDGET_PARENT),
                 ("offsetof(c_ui_widget, child)", WIDGET_CHILD), ("offsetof(c_ui_widget, next)", WIDGET_NEXT),
                 ("offsetof(c_ui_item_list, data)", LIST_DATA), ("offsetof(c_ui_list_entry, datum_index)", ITEM_DATUM),
                 ("offsetof(s_record_pool, maximum_count)", POOL_MAXIMUM), ("offsetof(s_record_pool, size)", POOL_SIZE),
                 ("offsetof(s_record_pool, high_water_index)", POOL_HIGH_WATER),
                 ("offsetof(s_record_pool, data)", POOL_DATA), ("offsetof(s_record_pool, bitmap)", POOL_BITMAP)])


@check
def read_buttons_follow_the_games_order():
    """The counts the runner reads are the ones input_read_gamepads keeps for
    the buttons the scripts press: analog button j from the pad's analog
    byte g_input_analog_button_index_table[j], digital button j from the mask g_input_digital_button_mask_table[j]; the
    runtime's names put A, B, X, Y first among the analog buttons and the
    d-pad up, down, left, right, start and back at bits 0x01 to 0x20.
    Also check how many focus moves a count of reads stands for (dpad_moves)."""
    text = read_source("input_gamepads.cpp")
    analog = [int(x, 0) for x in re.search(r"g_input_analog_button_index_table\[[^]]*\]\s*=\s*\{([^}]*)\}", text).group(
        1).split(",")]
    masks = [int(x, 0) for x in re.search(r"g_input_digital_button_mask_table\[[^]]*\]\s*=\s*\{([^}]*)\}", text).group(
        1).split(",")]
    runtime = {"a-button": ("analog", 0), "b-button": ("analog", 1), "x-button": ("analog", 2),
               "y-button": ("analog", 3), "black-button": ("analog", 4), "white-button": ("analog", 5),
               "left-trigger": ("analog", 6), "right-trigger": ("analog", 7), "dpad-up": ("bits", 0x01),
               "dpad-down": ("bits", 0x02), "dpad-left": ("bits", 0x04), "dpad-right": ("bits", 0x08),
               "start-button": ("bits", 0x10), "back-button": ("bits", 0x20), "left-thumb": ("bits", 0x40),
               "right-thumb": ("bits", 0x80)}
    # The runner reads the count of every button that a script may press.
    assert sorted(READ_BUTTONS) == sorted(PLAY.BUTTONS), READ_BUTTONS
    for button, off in READ_BUTTONS.items():
        kind, value = runtime[button]
        if kind == "analog":
            assert ANALOG_FRAMES <= off < BUTTON_FRAMES, button
            assert analog[off - ANALOG_FRAMES] == value, button
        else:
            assert BUTTON_FRAMES <= off < BUTTON_FRAMES + 8, button
            assert masks[off - BUTTON_FRAMES] == value, button
    assert [dpad_moves(n) for n in range(6)] == [0, 1, 1, 2, 3, 4]


@check
def run_py_has_what_the_windows_games_take_from_it():
    """The names the Windows games need from run.py as "menus" ("m" for short): each must be one of run.py's,
    and run.py must hand on no others for them."""
    games = read_file(os.path.join(ROOT, "port", "winplay", "games.py"))
    uses = set(re.findall(r"\b(?:menus|m)\.([A-Za-z_]+)\b", games))
    handed_on = re.findall(r"^from runner\.\w+ import (.*?)  # noqa: E402, F401$", read_file(run.__file__), re.M)
    assert uses == set(", ".join(handed_on).split(", ")) and all(hasattr(run, name) for name in uses), (uses, handed_on)


@check
def image_symbols_come_from_one_nm():
    """Check that repeated lookups share one nm call per image while its symbols stay cached.
    Repeated calls can delay the first reading by seconds on a busy machine.
    Parallel runs read several images, so each image needs its own symbols.
    The runner reads the symbols again when the image is linked again."""
    clang = shutil.which("clang")
    if not clang:
        raise Skip("no clang")
    with tempfile.TemporaryDirectory(dir=scratch_root()) as d:
        def link(name, pad):
            source = ("char before[%d] = {1}; char %s[16] = {1}; char %s[16] = {1};\n"
                      "int main(void) { return before[0]; }\n" % (pad, MANAGER, INPUT))
            return build_stand_in(os.path.join(d, name + ".elf"), source, clang)

        def direct(image, name):
            out = subprocess.run(["nm", image], capture_output=True, text=True).stdout
            return int([line.split()[0] for line in out.splitlines() if line.split()[-1] == name][0], 16)
        images = [link("one", 64), link("two", 4096)]
        want = dict((i, [direct(i, n) for n in (MANAGER, INPUT)]) for i in images)
        assert want[images[0]] != want[images[1]], want
        with patch("subprocess.run", wraps=subprocess.run) as run_process:
            for _ in range(3):
                for image in images:
                    assert [symbol_address(image, n) for n in (MANAGER, INPUT)] == want[image]
                    assert symbol_address(image, "no_such_global") is None
        calls = [call.args[0][0] for call in run_process.call_args_list]
        assert calls == ["nm", "nm"], calls
        link("one", 8192)
        assert symbol_address(images[0], INPUT) == direct(images[0], INPUT) != want[images[0]][1]


@check
def windows_symbols_and_counters_follow_the_loaded_image():
    """A symbol and a frame counter keep their offsets when the image loads at a different base."""
    program = WindowsProgram("test", "test")
    program.rows = [(IMAGE_BASE + 16, "_value")]
    program.watcher = SimpleNamespace(base=IMAGE_BASE * 2)
    assert program.address("value") == program.watcher.base + 16
    assert program.address("absent") is None
    with patch("runner.windows_program.windows_counter", side_effect=[(IMAGE_BASE + 32, "<Q"), None]):
        assert program.counter(None) == (program.watcher.base + 32, "<Q")
        assert program.counter(None) is None


@check
def a_missing_game_has_no_parent_to_signal():
    """If the game has already gone, leave its parent and all other processes alone."""
    with patch("runner.processes.process_fields", return_value=None) as read, \
            patch("runner.processes.open") as parent, patch("runner.processes.os.kill") as send:
        end_game(123)
        read.assert_called_once_with(123)
        parent.assert_not_called()
        send.assert_not_called()


# Sample session states inside and just beyond the live range (3 through 8).
LIVE_SESSION, INACTIVE_SESSION = 5, 9


@check
def session_start_words():
    """The guard's session rule: a start is the countdown flag of a live session, or the manager starting or running
    a game or match. A lobby at rest is not."""
    NO_STATE, PRE_GAME, START_GAME, IN_GAME, POST_GAME = 0, 1, 2, 3, 4
    JOINING, MATCHMAKING, START_MATCH, IN_MATCH, POST_MATCH = 5, 6, 7, 8, 9
    ESTABLISHED = 3  # The session state is separate from the manager state.
    assert session_start(None) is None
    assert session_start((None, None, None)) is None
    assert session_start((PRE_GAME, ESTABLISHED, 0)) is None
    assert session_start((PRE_GAME, None, None)) is None
    assert session_start((PRE_GAME, INACTIVE_SESSION, 1)) is None
    assert "countdown" in session_start((PRE_GAME, ESTABLISHED, 1))
    for state in (START_GAME, IN_GAME, START_MATCH, IN_MATCH):
        assert session_start((state, ESTABLISHED, 0)), state
    for state in (NO_STATE, PRE_GAME, POST_GAME, JOINING, MATCHMAKING, POST_MATCH):
        assert session_start((state, ESTABLISHED, 0)) is None, state
    old = {"second": 1.0, "screen": 0xda, "what": "campaign options"}
    assert guard_words(old) == "campaign options (0xda) opened"


@check
def session_offsets_in_the_consoles_layout():
    hold_places(["party_and_match_sessions.h", "network_session_records.h", "player_slots.h"], [
        ("offsetof(s_session_states, initialized)", MANAGER_INITIALIZED),
        ("offsetof(s_session_states, state)", MANAGER_STATE),
        ("offsetof(s_session_states, party_session)", MANAGER_SESSION),
        ("offsetof(c_network_game_session, state)", SESSION_STATE),
        ("offsetof(c_network_game_session, is_countdown_active)", SESSION_COUNTDOWN),
        ("offsetof(c_network_game_session, member_count)", SESSION_MEMBERS),
        ("offsetof(c_network_game_session, player_count)", SESSION_PLAYERS), ("sizeof(s_player_slot_view)", SLOT_SIZE),
        ("offsetof(s_player_slot_view, flags)", SLOT_FLAGS),
        ("offsetof(s_player_slot_view, profile_index)", SLOT_PROFILE),
        ("offsetof(s_player_slot_view, session_user_index)", SLOT_SESSION_USER),
        ("offsetof(s_player_slot_sign_in_view, sign_in_profile) + offsetof(s_player_slot_profile, controller_index)", SLOT_OWNER),
        ("sizeof(s_player_slot_sign_in_view)", SLOT_SIZE)])
    # the signed-in bit: the flags' bit-fields before signed_in take 4 bits
    header = read_source("player_slots.h")
    view = header[header.index("struct s_player_slot_view\n"):]
    fields = re.search(r"struct\s*\{(.*?)\}", view[view.index("dword flags;"):], re.S).group(1)
    before = fields[:fields.index("signed_in")]
    widths = [int(w) for w in re.findall(r":\s*(\d+)\s*;", before)]
    assert SLOT_SIGNED_IN == 1 << sum(widths), (widths, SLOT_SIGNED_IN)
    assert PLAYER_SLOTS in header, "player_slots.h does not name the slots' global"


@check
def team_offsets_in_the_consoles_layout():
    """The offsets of the readings of teams and variants (read_facts, read_builtins)
    under the console's layout (clang): the session's
    variant, the variant's engine and flags, the slots' team and handicap,
    the finish countdown, the saved game cache's built-in files."""
    hold_places(
        ["party_and_match_sessions.h", "network_session_records.h", "player_slots.h", "game_variant_validation.h",
         "globals.h", "saved_game_storage.h", "mp_pause_game.h"],
        [("offsetof(c_network_game_session, multiplayer_rules)", SESSION_VARIANT),
         ("offsetof(s_game_variant, engine_type)", VARIANT_ENGINE),
         ("offsetof(s_game_variant, rule_flags)", VARIANT_FLAGS),
         ("offsetof(s_game_variant, round_limit)", VARIANT_FLAGS + 4), ("offsetof(s_player_slot_view, team)", SLOT_TEAM),
         ("offsetof(s_current_game, finish_countdown_started)", FINISH_FLAG),
         ("offsetof(s_current_game, finish_ticks_left)", FINISH_TICKS),
         ("offsetof(s_saved_game_storage_cache, builtin_file_count)", BUILTIN_COUNT),
         ("offsetof(s_saved_game_storage_cache, builtin_files)", BUILTIN_FILES),
         ("sizeof(s_saved_game_builtin_file)", BUILTIN_SIZE),
         ("offsetof(s_saved_game_builtin_file, data)", BUILTIN_DATA), ("k_saved_game_builtin_file_count", BUILTIN_MAX)])
    screens = "menu_screens.cpp"
    handicap = re.search(r"handicap = (\(\(\w+ \*\)g_player_slots\)\[\w+\]\.\w+);", source_in_numbers(screens)).group(1)
    assert place_read(screens, handicap) == SLOT_HANDICAP, handicap
    for name in (GAME_OPTIONS, TAGS, SAVED_CACHE):
        assert subprocess.run(["grep", "-rlq", name, os.path.join(ROOT, "include")]).returncode == 0, name


@check
def team_bits_from_the_source():
    """Checks the runner's team bits against the game's variant flags, pause menu, settings and defaults.
    In a custom game the pause menu allows a switch when the variant permits switching and either enables teams
    or allows no team. Also checks the length of the finish countdown."""
    header = read_source("game_variant_validation.h")
    view = header[header.index("dword rule_flags;", header.index("struct s_game_variant\n")):]
    view = view[:view.index("};")]
    bit, bits = 0, {}
    for name, width in re.findall(r"dword\s+(\w+)\s*:\s*(\d+)\s*;", view):
        bits[name] = bit
        bit += int(width)
    assert (bits["teams_enabled"], bits["allows_no_team"], bits["allows_team_switching"]) == (0, 5, 6), bits
    assert sum(1 << b for b, _ in VARIANT_BITS) == VARIANT_BIT_MASK == 0x61
    body = source_function("mp_pause_game.cpp", "bool mp_pause_game_can_change_teams()")
    assert re.search(
            r"\(TEST_FIELD_BIT\(variant->teams_enabled\)\s*\|\|\s*TEST_FIELD_BIT\(variant->allows_no_team\)\)\s*&&\s*"
            r"TEST_FIELD_BIT\(variant->allows_team_switching\)",
            body), body
    settings = variant_setting_fields()
    for index, want in ((0x16, 6), (0xd, 5)):
        assert settings[index] == ("bit", VARIANT_FLAGS, want), (index, settings[index])
    assert ("result.rule_flags = (result.rule_flags & k_variant_default_keep_mask) | "
            "k_variant_default_rules;") in header
    keep = int(re.search(r"#define k_variant_default_keep_mask (0x[0-9a-f]+)", header).group(1), 16)
    rules = int(re.search(r"k_variant_default_rules = (0x[0-9a-f]+)", header).group(1), 16)
    assert (keep, rules) == (0xffff8f9b, 0xf9a)
    assert keep & 0x60 == 0 and rules & 0x60 == 0
    assert re.search(r"#define k_game_finish_countdown_seconds 7\.0f",
                     read_source("game_loop.h"))


@check
def session_player_records_in_the_consoles_layout():
    """Check how read_session_players finds player records and how the game fills them in.
    Use clang with the console's layout to check the player mask, the records and the member
    indices for this copy, the host and the leader. Check each record's member, slot and
    two blocks of properties, including the team and handicap in each block.
    Each copy records the slot's handicap and limits the requested team to 0 through 16.
    Session messages carry only 0 through 15. Both allow no team.
    The host writes the requested and assigned properties for local and remote players.
    Check who leads the session, which team the host assigns and how the game tests for fewer
    than two active teams when several sides play."""
    hold_places(["party_and_match_sessions.h", "network_session_records.h", "window_channels.h"], [
        ("offsetof(c_network_game_session, player_mask)", SESSION_PLAYER_MASK),
        ("offsetof(c_network_game_session, players)", SESSION_PLAYER_RECORDS),
        ("sizeof(s_network_session_player)", PLAYER_RECORD_SIZE),
        ("sizeof(((c_network_game_session *)0)->players) / sizeof(s_network_session_player)", PLAYER_RECORD_COUNT),
        ("offsetof(s_network_session_player, member_index)", PLAYER_RECORD_MEMBER),
        ("offsetof(s_network_session_player, slot)", PLAYER_RECORD_SLOT),
        ("offsetof(s_network_session_player, requested_properties)", PLAYER_RECORD_ASKED),
        ("offsetof(s_network_session_player, assigned_properties)", PLAYER_RECORD_SET),
        ("sizeof(s_player_properties) - sizeof(((s_network_session_player *)0)->requested_properties)", 0),
        ("offsetof(s_player_properties, team)", PROPERTIES_TEAM),
        ("offsetof(s_player_properties, handicap)", PROPERTIES_HANDICAP),
        ("offsetof(c_network_game_session, host_member_index)", SESSION_HOST_MEMBER),
        ("offsetof(c_network_game_session, local_member_index)", SESSION_OWN_MEMBER),
        ("offsetof(c_network_game_session, leader_index)", SESSION_LEADER_MEMBER),
        ("offsetof(c_window_manager, edited_variant)", EDITED_VARIANT)])
    peers = "network_session_host_and_peers.cpp"
    session = read_source(peers)
    # the leader: the pause list's end game asks whether this copy's member is the leader's, and removing the leader's
    # member makes member 0 the leader
    leader = source_function("network_session_leader_query.cpp", "network_session_is_led_locally")
    assert "session->local_member_index == session->leader_index" in leader, leader[:400]
    assert "if (session->leader_index == member_index)\n\t\tsession->leader_index = 0;" in session
    asked = source_function(peers, "bool network_session_player_set_properties")
    assert "memcpy(player->requested_properties, properties" in asked and "assigned_properties" not in asked, asked
    assigned = source_function(peers, "bool network_session_host_set_player_properties")
    assert "memcpy(session->players[player_index].assigned_properties, properties" in assigned and \
        "requested_properties" not in assigned, assigned
    # this copy's member and the host's: a copy adds its own players on
    # local_member_index, sends its leave to
    # host_member_index, and a copy that takes the session over keeps
    # host_member_index as the previous host and sets it to its own member
    assert "network_session_add_local_player(session, session->local_member_index, slot, identity);" in session
    leave = named_numbers(peers)["_network_message_type_leave_session"]
    assert ("network_session_send_to_member(session, session->host_member_index, 2, %s," % leave
            in source_in_numbers(peers))
    took = source_function(peers, "void __stdcall network_session_become_host")
    assert "long previous_host = session->host_member_index;" in took and \
        "session->host_member_index = session->local_member_index;" in took, took
    # The record keeps the slot's handicap and limits the requested team unless it is NONE.
    body = source_function("player_slot_state.cpp", "void player_slot_get_session_record")
    assert "record->handicap = (char)slot->handicap;" in body and \
        "team = slot->team;" in body, body
    # The host tests the teams bit in the rule flags located by team_offsets_in_the_consoles_layout.
    assert VARIANT_FLAGS == 0x48
    host = source_in_numbers("session_local_users.cpp")
    body = host[host.index("void network_session_interface_update_player_properties("):]
    body = body[:body.index("\n}")]
    assert re.search(r"if \(team == -1\)\s*properties\.team = team;\s*"
                     r"else if \(variant->rule_flags & 1\)", body), body
    assert "properties.team = (char)player_index;" in body and "requested_team > 7" in body, body
    # game_engine_count_teams_still_in_play counts each team once if a player who has not left is in play or
    # has the connected flag clear. With several sides, fewer than two active teams trigger a round win request
    # in a running game. Distributed clients skip this check.
    engine = "game_engine_shared_rules.cpp"
    body = source_function(engine, "void game_engine_count_teams_still_in_play")
    assert re.search(r"if \(!\(active_teams & bit\)\)\s*\{\s*active_teams \|= bit;\s*active_counted\+\+;", body), body
    body = source_function(engine, "bool game_engine_find_last_side_in_play")
    assert "result = active_count < 2;" in body, body


@check
def the_row_with_the_focus_from_a_stand_in_memory():
    """Check how read_focus finds the selected row and counts the rows on the top screen.
    A scrolling list moves records under the visible items. The selected row comes from the record
    the focused item shows. Unused records do not count. For buttons, count the buttons among
    the parent's first 256 children, including the focused button if it is among them.
    In a list with a record pool, an item with no assigned record gives row zero and the list's row count.
    Without a pool, the reader counts sibling items to find the row and row count.
    A screen with no focused list item or button gives row zero and no count.
    A focus on another screen or a record the pool no longer holds gives no reading."""
    SCREEN, LIST, ITEM, BUTTON, TEXT = 0, 1, 2, 3, 6
    mem = FakeMemory()
    base, screen, lst, pool, data, bits, other = 0x1000, 0x4000, 0x5000, 0x7000, 0x8000, 0x9000, 0xb000
    window, off = next(w for w in WINDOWS if w[0] == "5.4")
    items = [0x6000 + i * 0x80 for i in range(3)]

    def widget(at, kind, parent, child=0, following=0):
        for place, value in ((WIDGET_TYPE, kind), (WIDGET_PARENT, parent), (WIDGET_CHILD, child),
                             (WIDGET_NEXT, following)):
            mem.put(at + place, value)

    def focus(at):
        mem.put(base + off + WINDOW_FOCUS, at)
        return read_focus(mem, base)

    assert read_focus(mem, base) is None, "a row with no screen open"
    mem.put(base + off, screen)
    widget(screen, SCREEN, 0, lst)
    mem.put(screen + SCREEN_ID, 0xce)
    widget(lst, LIST, screen, items[0])
    mem.put(lst + LIST_DATA, pool)
    for i, item in enumerate(items):
        widget(item, ITEM, lst, 0, items[i + 1] if i + 1 < len(items) else 0)
    # (the profiles' list has room for 0x1001 rows, the variants' for 0x1066) entries of 8 bytes, of which 3, 4, 9, 33,
    # 34 and 36 are used, below a high water index of 37 (the bit of 38 is no entry's)
    used = [3, 4, 9, 33, 34, 36]
    for place, value in ((POOL_MAXIMUM, 0x1066), (POOL_SIZE, 8), (POOL_HIGH_WATER, 37),
                         (POOL_DATA, data), (POOL_BITMAP, bits)):
        mem.put(pool + place, value)
    word = sum(1 << i for i in used + [38])
    mem.put(bits, word)
    mem.put(bits + 4, word >> 32)
    for i in used:
        mem.put(data + 8 * i, 0x8100 + i, 2)
    # the list scrolled to its end: the middle item shows its fifth row
    for item, i in zip(items, (33, 34, 36)):
        mem.put(item + ITEM_DATUM, (0x8100 + i) << 16 | i)
    row = focus(items[1])
    assert row == [window, 0xce, 5, 6], row
    # a widget inside the item (a pane's text) is that item's row too
    widget(other, TEXT, items[2])
    row = focus(other)
    assert row == [window, 0xce, 6, 6], row
    # the datum's entry used again by another datum: a list being rebuilt
    mem.put(data + 8 * 34, 0x8200, 2)
    row = focus(items[1])
    assert row is None, row
    mem.put(items[1] + ITEM_DATUM, NO_DATUM)
    row = focus(items[1])
    assert row == [window, 0xce, 0, 6], row
    rows = focus(lst), focus(screen), focus(0)
    assert rows == ([window, 0xce, 0, None],) * 3, rows
    # buttons: the second of two, with a text between them
    widget(items[0], BUTTON, screen, 0, other)
    widget(other, TEXT, screen, 0, items[2])
    widget(items[2], BUTTON, screen)
    mem.put(screen + WIDGET_CHILD, items[0])
    row = focus(items[2])
    assert row == [window, 0xce, 2, 2], row
    # a focus left on a screen that is no longer the window's
    widget(items[2], BUTTON, 0xa000)
    row = focus(items[2])
    assert row is None, row
    # a window over it takes the reading
    mem.put(base + dict(WINDOWS)["1.4"], 0xa000)
    mem.put(0xa000 + SCREEN_ID, 7)
    row = read_focus(mem, base)
    assert row == ["1.4", 7, 0, None], row


SESSION, WINDOW_SCREEN = 0x20000, 0x60000          # where session_in_memory puts the session, and the screen on top
GAME_OPTIONS_SCREEN = 0xde                         # that screen's id: the lobby's game options


def session_in_memory():
    """Build a live session in memory laid out like the game's.
    The session has a variant and two players. The memory also holds one signed-in slot,
    a game that is ending and the lobby's game options.
    Return the memory, the addresses of its globals and the window that shows the top screen."""
    mem = FakeMemory()
    addrs = {SESSION_MANAGER: 0x100, PLAYER_SLOTS: 0x1000, GAME_OPTIONS: 0x200, TIME_GLOBALS: 0x210, MANAGER: 0x8000,
             TAGS: 0x220, SAVED_CACHE: 0x230}
    window, off = WINDOWS[3]
    for at, value in ((0x100 + MANAGER_SESSION, SESSION), (SESSION + SESSION_STATE, LIVE_SESSION),
                      (SESSION + SESSION_VARIANT + VARIANT_ENGINE, 1),
                      (SESSION + SESSION_VARIANT + VARIANT_FLAGS, 0xf9b),
                      (0x1000 + SLOT_SIZE + SLOT_FLAGS, SLOT_SIGNED_IN), (0x1000 + SLOT_SIZE + SLOT_TEAM, 0xffffffff),
                      (0x1000 + SLOT_SIZE + SLOT_HANDICAP, 3), (0x200, 0x40000), (0x40000 + FINISH_TICKS, 205),
                      (0x210, 0x50000), (0x50000 + TIME_TICK, 1234), (0x8000 + off, WINDOW_SCREEN),
                      (WINDOW_SCREEN + SCREEN_ID, GAME_OPTIONS_SCREEN), (WINDOW_SCREEN + OPTION_CATEGORY, 0x16),
                      (WINDOW_SCREEN + OPTION_LIST, 0x70000), (0x70000 + OPTION_LIST_COUNT, 3),
                      (0x70000 + OPTION_LIST_REFS, 0x71000), (0x220, 0x80000), (SESSION + SESSION_OWN_MEMBER, 0),
                      (SESSION + SESSION_HOST_MEMBER, 0), (SESSION + SESSION_LEADER_MEMBER, 0),
                      (SESSION + SESSION_PLAYER_MASK, 0b101)):
        mem.put(at, value)
    for at in (0x100 + MANAGER_INITIALIZED, 0x40000 + FINISH_FLAG, 0x50000 + TIME_ACTIVE):
        mem.put(at, 1, 1)
    for i, (index, setting) in enumerate([(0x10005, 0x2), (0x20007, 0x16), (0xffffffff, None)]):
        mem.put(0x71000 + i * OPTION_REF_SIZE + OPTION_REF_INDEX, index)
        if setting is not None:
            mem.put(0x80000 + (index & 0xffff) * TAG_SIZE + TAG_DATA, 0x90000 + i * 0x100)
            mem.put(0x90000 + i * 0x100, setting)
    # records 0 and 2 in use: the first this copy's and the host's (team 1 asked and set, handicap 3), the other on
    # member 1 (no team asked, team 0 set by the host)
    for record, member, slot, asked, given in ((0, 0, 0, (1, 3), (1, 3)), (2, 1, 0, (0xff, 2), (0, 2))):
        at = SESSION + SESSION_PLAYER_RECORDS + record * PLAYER_RECORD_SIZE
        mem.put(at + PLAYER_RECORD_MEMBER, member)
        mem.put(at + PLAYER_RECORD_SLOT, slot)
        for block, (team, handicap) in ((PLAYER_RECORD_ASKED, asked), (PLAYER_RECORD_SET, given)):
            mem.put(at + block + PROPERTIES_TEAM, team, 1)
            mem.put(at + block + PROPERTIES_HANDICAP, handicap, 1)
    return mem, addrs, window


@check
def extra_screen_checks_keep_the_last_reading():
    """A failed check after a move or button press keeps the screen. A failed regular check clears it."""
    watch = Watch(None)
    watch.mem, watch.at, _ = session_in_memory()
    watch.at[INPUT] = 0x30000
    watch.start = 0
    watch.look_at_state(0)
    previous = watch.screens
    assert previous and previous[0]
    with patch("runner.watch.read_screens", return_value=None), patch("runner.watch.time.time", return_value=1):
        watch.closer_until = 2
        watch.screens_read = 1
        watch.look()
        assert watch.screens == previous
        watch.mem.put(watch.at[INPUT] + INPUT_STATES + ANALOG_FRAMES, 1, 1)
        watch.look_at_buttons()
        assert watch.screens == previous and watch.reads[0]["top"] == GAME_OPTIONS_SCREEN, watch.reads
        watch.look_at_state(1)
        assert watch.screens is None


# Check that zeroed memory gives no facts. The players' entry still has its four local slots, each of them empty.
def empty_memory_yields_no_facts(addrs):
    assert read_facts(FakeMemory(), addrs) == {
        "variant": None, "players": [None] * 4, "finish": None, "tick": None, "options": None,
        "session players": None, "edited variant": None}


# Check the variant's engine and team bits, the local slot, both players, the countdown, the tick and the option rows.
def the_live_reading_matches_the_stand_in(facts, players, window):
    assert facts == {"variant": [1, 1], "players": [None, [-1, 3], None, None], "finish": [1, 205], "tick": 1234,
                     "options": [window, 0x16, [0x2, 0x16, None]], "session players": players,
                     "edited variant": None}, facts


def the_table_shows_the_live_session(facts, window):
    words = facts_words((12.5, facts))
    for part in ("12.5: lobby variant engine 1, teams;", "players (team/handicap) - -1/3 - -",
                 "session players 0 0.0 1/3 *hl | 2 1.0 none>0/2", "finish countdown on, 205 ticks left", "tick 1234",
                 "game options in window %s, category 0x16, rows' settings 0x2 0x16 -" % window):
        assert part in words, (part, words)


# Check that the watch notices a change to the second player's requested and assigned teams.
def a_team_change_gives_a_new_reading(facts, players):
    moved = dict(players, players=[[0, 0, 0, 1, 3, 1, 3], [2, 1, 0, 1, 2, 1, 2]])
    assert facts_key(dict(facts, **{"session players": moved})) != facts_key(facts)


# Check that the watch ignores passing ticks until the finish countdown runs out.
def the_countdown_gives_a_new_reading_at_zero(facts):
    ticking = [dict(facts, tick=tick, finish=[1, left]) for tick, left in ((1, 100), (2, 99), (2, 0))]
    assert facts_key(ticking[0]) == facts_key(ticking[1]) != facts_key(ticking[2])


# Check that the reader ignores the variant and player records still in memory during a host election.
def an_inactive_session_yields_no_variant_or_players(mem, addrs):
    mem.put(SESSION + SESSION_STATE, INACTIVE_SESSION)
    facts = read_facts(mem, addrs)
    assert facts["variant"] is None and facts["session players"] is None, facts


@check
def facts_from_a_stand_in_memory():
    """Check what the runner reads from memory, how the table reports it and when the watch records a change."""
    mem, addrs, window = session_in_memory()
    empty_memory_yields_no_facts(addrs)
    facts = read_facts(mem, addrs)
    players = {"own": 0, "host": 0, "leader": 0, "players": [[0, 0, 0, 1, 3, 1, 3], [2, 1, 0, -1, 2, 0, 2]]}
    the_live_reading_matches_the_stand_in(facts, players, window)
    the_table_shows_the_live_session(facts, window)
    a_team_change_gives_a_new_reading(facts, players)
    the_countdown_gives_a_new_reading_at_zero(facts)
    an_inactive_session_yields_no_variant_or_players(mem, addrs)


@check
def a_copys_own_players_the_hosts_and_the_leaders_are_marked():
    """Check how the table marks players on the host's copy and on a guest's copy.
    A star (*) marks this copy's players, h marks the host's and l marks the leader's.
    Check that h and l appear on different machines' players when a guest takes over as host
    and the original leader stays in charge. A reading with no leader gets no l mark."""
    mem, addrs, _ = session_in_memory()
    for own, host, words in ((0, 0, "0 0.0 1/3 *hl | 2 1.0 none>0/2"), (1, 0, "0 0.0 1/3 hl | 2 1.0 none>0/2 *"),
                             (1, 1, "0 0.0 1/3 l | 2 1.0 none>0/2 *h")):
        mem.put(SESSION + SESSION_OWN_MEMBER, own)
        mem.put(SESSION + SESSION_HOST_MEMBER, host)
        players = read_facts(mem, addrs)["session players"]
        assert (players["own"], players["host"], players["leader"]) == (own, host, 0), players
        shown = session_players_words(players)
        assert shown == words, shown
    del players["leader"]
    shown = session_players_words(players)
    assert shown == "0 0.0 1/3 | 2 1.0 none>0/2 *h", shown


@check
def the_variant_under_edit_is_read_while_it_is_edited():
    """The runner reports the variant under edit when it finds an editing screen and cannot read a session variant.
    It scans windows from the top through the first options screen. A lobby's options screen hides editing screens
    below it."""
    mem, addrs, _ = session_in_memory()
    mem.put(SESSION + SESSION_STATE, INACTIVE_SESSION)
    mem.put(0x8000 + EDITED_VARIANT + VARIANT_ENGINE, 1)
    mem.put(0x8000 + EDITED_VARIANT + VARIANT_FLAGS, 0xf9b)
    assert read_facts(mem, addrs)["edited variant"] is None
    for screen in EDIT_SCREENS:
        mem.put(WINDOW_SCREEN + SCREEN_ID, screen)
        assert read_facts(mem, addrs)["edited variant"] == [1, 1], screen
    mem.put(0x8000 + EDITED_VARIANT + VARIANT_FLAGS, 0xf9b | 0x40)
    edited = read_facts(mem, addrs)
    assert edited["edited variant"] == [1, 0x41], edited
    assert facts_key(edited) != facts_key(dict(edited, **{"edited variant": [1, 1]}))
    assert "variant under edit engine 1, teams + team changes" in facts_words((3.0, edited)), edited
    mem.put(SESSION + SESSION_STATE, LIVE_SESSION)
    assert read_facts(mem, addrs)["edited variant"] is None


@check
def the_finish_countdown_has_its_lines():
    """The finish countdown's lines in a table: when it came on, and when it ran out or that it still went on."""
    mem, addrs, _ = session_in_memory()
    facts = read_facts(mem, addrs)
    rows = [(second, dict(facts, finish=finish, tick=tick)) for second, finish, tick in (
        (1.0, [0, 0], 10), (2.0, [1, 208], 1234), (9.0, [1, 0], 1444), (11.0, [0, 0], 0))]
    began = "finish countdown: on at 2.0 s (tick 1234, 208 ticks left), "
    lines = finish_lines(rows)
    assert lines == [began + "ran out at 9.0 s (tick 1444): 7.0 s"], lines
    # Repeated zeroes report once. After switch-off a fresh countdown can stop early.
    again = [(12.0, {"finish": [1, 3]}), (13.0, {}), (14.0, {"finish": [0, 0]})]
    assert finish_lines(rows[:3] + rows[2:] + again) == lines + [
        "finish countdown: on at 12.0 s (tick None, 3 ticks left), off again at 14.0 s"]
    assert finish_lines(rows[2:3]) == [
        "finish countdown: on at 9.0 s (tick 1444, 0 ticks left), still on at the last reading"]
    lines = finish_lines(rows[:2])
    assert lines == [began + "still on at the last reading"], lines


@check
def button_counts_need_a_complete_read_of_all_pads():
    """The first and last pads have separate counts. A short read loses the whole reading."""
    base = 16
    mem = FakeMemory(base + INPUT_STATES + INPUT_PADS * INPUT_STATE_SIZE)
    mem.put(base + INPUT_STATES + ANALOG_FRAMES, 255, 1)
    mem.put(base + INPUT_STATES + 3 * INPUT_STATE_SIZE + BUTTON_FRAMES, 7, 1)
    counts = read_counts(mem, base)
    assert len(counts) == 64 and counts[0, "a-button"] == 255 and counts[3, "dpad-up"] == 7
    assert counts[0, "dpad-up"] == counts[3, "a-button"] == 0
    mem.data.pop()
    assert read_counts(mem, base) is None


@check
def the_session_state_has_a_sign():
    """Check that the reader treats the session state as a signed 32-bit integer. Zero means no state."""
    mem, addrs, _ = session_in_memory()
    for value, expected in ((0, 0), (0x7fffffff, 2147483647), (0x80000000, -2147483648), (0xffffffff, -1)):
        mem.put(SESSION + SESSION_STATE, value)
        assert read_session(mem, addrs[SESSION_MANAGER])[1] == expected


@check
def the_built_in_variants_are_read():
    """The built-in variants in the saved games' cache, with the profiles there (file type 0) left out; a count that
    cannot be is no reading."""
    mem, addrs, _ = session_in_memory()
    assert read_builtins(mem, addrs) is None
    mem.put(0x230, 0xa0000)
    mem.put(0xa0000 + BUILTIN_COUNT, 4)
    for i, (kind, engine, flags) in enumerate([(0, 0, 0), (7, 1, 0xf9b | 0x40), (1, 2, 0xf9a), (7, 1, 0xf9b)]):
        entry = 0xa0000 + BUILTIN_FILES + i * BUILTIN_SIZE
        mem.put(entry, kind)
        mem.put(entry + BUILTIN_DATA + VARIANT_ENGINE, engine)
        mem.put(entry + BUILTIN_DATA + VARIANT_FLAGS, flags)
    got = read_builtins(mem, addrs)
    assert got == [[7, 1, 0x41], [1, 2, 0], [7, 1, 1]], got
    words = builtins_words(got)
    assert words == (
        "3 built-in variants; engine 1: 2 (teams 1,2; no-team entry none; team changes 1); engine 2: 1 (teams none; "
        "no-team entry none; team changes none)"), words
    mem.put(0xa0000 + BUILTIN_COUNT, BUILTIN_MAX + 1)
    assert read_builtins(mem, addrs) is None
    # The reader must be able to read the type, engine and flags even for a profile it skips.
    mem.put(0xa0000 + BUILTIN_COUNT, 1)
    assert read_builtins(mem, addrs) == []
    del mem.data[0xa0000 + BUILTIN_FILES + BUILTIN_DATA + VARIANT_FLAGS:]
    assert read_builtins(mem, addrs) is None


@check
def a_game_without_its_fonts_is_told_of():
    """Check that the runner counts text styles with a font using the constants in the game's header.
    Report missing fonts only when the last count is zero. Before the game sets up its fonts,
    all styles appear to use the first font."""
    header = read_source("font_loading.h")
    for name, value in (("k_font_table_slot_count", TEXT_STYLES), ("k_unused_font_table_slot", NO_FONT)):
        assert re.search(r"\b%s = %d," % (name, value), header), (name, value)
    source = read_source("font_loading.cpp")
    assert re.search(r"\blong %s\[k_font_table_slot_count\];" % FONT_TABLE, source)
    mem = FakeMemory(0x1000)
    for fonts in ([0] * TEXT_STYLES, [0, 1, 2] + [NO_FONT] * (TEXT_STYLES - 3), [NO_FONT] * TEXT_STYLES):
        for i, font in enumerate(fonts):
            mem.put(0x100 + 4 * i, font)
        assert read_fonts(mem, {FONT_TABLE: 0x100}) == sum(font != NO_FONT for font in fonts), fonts
    assert read_fonts(mem, {FONT_TABLE: None}) is None
    table = {"settings": {"ends": "any"}, "stop": "the runner ended the run", "ended": {"stopped": True}, "presses": []}
    for rows, wrong in (([], False), ([[1.0, 11]], False), ([[1.0, 11], [2.0, 0]], True), ([[1.0, 0], [2.0, 9]], False)):
        assert any("no text" in fault for fault in path_faults(dict(table, fonts=rows))) == wrong, rows
