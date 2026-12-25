#!/usr/bin/env python3
"""port/menus/run.py: play every menu path of the native port and table it.

Runs each gamepad script of port/menus/scripts through the run harness
port/play/run.py (called, never copied), on the user's own copy of the
game's data, with link.py's sampler reading the window manager's screens
while the run goes. For each script it writes a table under build/menus/:
each press with the run second it reached the game, the screen on top
before and after it (by the screen id and class name the game source
gives), whether that is the screen the script line names, and the newest
frame kept before the next press as a checksum and counts only; then the
screens reached in order, the furthest frame and second, and where the run
stopped.

    python3 port/menus/run.py                      # every script, one after another
    python3 port/menus/run.py settings online      # some of them
    python3 port/menus/run.py settings --look      # keep PNG copies to look at
    python3 port/menus/run.py settings --every-frame  # every frame's pixel counts, no picture kept
    python3 port/menus/run.py --dry-run            # the commands only
    python3 port/menus/run.py --table-only settings  # the table again from the last run
    python3 port/menus/run.py --clean              # delete frames and scratch roots

A script may carry its own run settings on a comment line that starts
with '# menus:' (port/play/run.py options: --seconds, --tag, --env,
--link-arg, --graphics, --port-opt, --sample, --every, --online-loopback,
--cache; and the runner's own --game-start and --preferences). Frames are kept
only as numbers: once a table is written the run's frame folder is deleted
unless --look asks to keep it (delete it with --clean). Python 3, standard
library only; paths are taken from this file's place.

While a run goes the runner reads the game itself (an ancestor may read its
memory): the window manager's screens, and the game's own count of the frames
each gamepad button has been down. That gives the second and screen at which
the game read each press, and two run settings. The guard stops a run the
moment a campaign screen opens, or the moment a game start is asked for in a
lobby (the network session's countdown, or the session manager past its
pre-game state); a script whose settings line gives --game-start starts a split
screen or system link game on purpose, so for it the guard stops only at a
campaign screen, and its steps in the game count from the level's start (the
runtime's 'level mark'). It also reads the session's game variant (its engine
and team bits), each player's team and handicap, the finish countdown, a game
options screen's rows and the built-in variants, and before each run that keeps
port/play's cache the kept preferences file is deleted, so the lobby starts
from the game's defaults (by port/play's own --forget-preferences;
--preferences frozen hands it --freeze-preferences instead, which keeps the map
copies, and --preferences kept does nothing). On a loaded machine a game's
start and end take a minute or more of the run's clock; --slack SECONDS plays
copies of the game-start scripts that wait that much longer for both, in every
copy of a group alike. The other way, --draw-frames WHAT has the device draw
only some of the frames, so the game keeps its own pace on a loaded machine,
and --pace FACTOR then plays copies of the scripts with every wait that much
shorter. --ready SECONDS makes the steps from here, one by one, a press once
the screen and row its comment names are up, and ends the run after the last
step (ReadyClock, StepDriver). A game-start script's level mark is the
runtime's own (it counts a level whose start falls between two of its looks
too), and the table gives the runtime's level lines. The runner reads the
session's player records (each player's member, slot, and the team and handicap
its own copy asked for and the host set), so a copy's table shows the other
copies' players.

A d-pad move is a tap (the runtime's `TIME tap BUTTON`: down for exactly one of
the game's reads, so it moves the focus once at any frame rate); a step of a
second gamepad has the pad word (`TIME pad 2 ACTION ...`). When
port/play/run.py's script reader does not know a form (a harness from another
tree may know neither), the runner hands it a copy of the script with each such
line turned into a comment and the runtime's followed file
(HALO2_PORT_GAMEPAD_SCRIPT_FOLLOW=1), and appends those lines, with their own
times, once the game runs; a reader that knows both gets the script as it is. A
held d-pad press (a script from elsewhere) still has the gate: once the game
has read it twice the runner stops the game process (SIGSTOP) until the script
has let the button go, then lets it go on (SIGCONT).
"""

import argparse
import glob
import io
import importlib.util
import json
import os
import re
import shlex
import shutil
import signal
import struct
import subprocess
import sys
import tempfile
import threading
import time
import traceback
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)        # (a test loads this file from another folder)
import films as showing  # noqa: E402  (port/menus/films.py)
import frames as counting  # noqa: E402  (port/menus/frames.py)
import games as playing  # noqa: E402  (port/menus/games.py)
import saves as keeping  # noqa: E402  (port/menus/saves.py)
import settings as measuring  # noqa: E402  (port/menus/settings.py)
import windows  # noqa: E402  (port/menus/windows.py)

ROOT = os.path.dirname(os.path.dirname(HERE))
SCRIPTS = os.path.join(HERE, "scripts")
PLAY_RUN = os.path.join(ROOT, "port", "play", "run.py")
PLAY_OUT = os.path.join(ROOT, "build", "play")
MENUS_OUT = os.path.join(ROOT, "build", "menus")
SRC = os.path.join(ROOT, "src")

# The window manager (g_window_manager, include/window_channels.h; its size and two
# field offsets are checked there): the 'current' screen pointer of each
# window, by channel and index as window_manager_get_channel_window maps them, and the
# screen's id (c_ui_screen::screen_id, +0x70). Channels from the top
# down, as c_widget::widget_has_overlying_window lists the windows over a screen.
# In a game each player's pause screen opens in channel 5, in that
# player's own window (window_manager_handle_multiplayer_event: index 0 to
# 3, controller_get_window_index), and its dialogs and pages in the same window
# (dialog_choice_show_default(screen->get_channel(), screen->get_window_slot(), ...)), so the
# runner reads channel 5's windows 1 to 3 as well.
WINDOWS = [("0", 0x40c), ("1.4", 0x3d4), ("1.0", 0x2f4), ("2", 0x618), ("3.4", 0x2bc), ("3.0", 0x1dc),
           ("4", 0x450), ("5.4", 0x19c), ("5.3", 0x15c), ("5.2", 0x11c), ("5.1", 0xdc), ("5.0", 0x9c),
           ("other", 0x34)]
SCREEN_ID = 0x70
# a dialog's id (c_dialog_screen::dialog_id, +0x610, checked in
# src/window_manager_events.cpp); dialogs open in channels 1 and 3, and a
# controller's reconnect dialog in channel 0 (controller_reconnect_dialog_update:
# dialog_ok_show(0, 0x1c + the controller, ...))
DIALOG_ID = 0x610
DIALOG_WINDOWS = [("0", 0x40c), ("1.4", 0x3d4), ("3.4", 0x2bc), ("5.3", 0x15c), ("5.2", 0x11c), ("5.1", 0xdc),
                  ("5.0", 0x9c)]
DIALOG_SCREENS = (7, 8, 0xf0)
MANAGER = "g_window_manager"
# --times: beside a path's table, what was read at each of its frames
# (frames.py), and the graphics device's own times of each
FRAMES_KEPT, PARTS_KEPT = ".frames.tsv", ".parts.tsv"
PARTS_ENV = "HALO2_PORT_GRAPHICS_TIMES"
# The variant settings screens all share an id per kind, so the runner also
# reads which one is open, from the field the game's own load procedures
# write into the screen they made (src/profile_and_variant_screens.cpp: variant_category_screen_open
# sets the category screen's type at +0xc9c, variant_setting_screen_open the value
# screen's setting at +0x9b4): the category a variant editing entry or the
# lobby's game options opened, and the setting whose values are listed.
SCREEN_DETAILS = {0xdd: (0xc9c, "category"), 0xde: (0xc9c, "category"), 0xdf: (0x9b4, "setting")}

# The input globals (g_input_globals, include/input_gamepads.h, which checks the
# layout; test.py checks these offsets under the console's layout): four
# gamepads' states from +0x24, 0x48 bytes each; in each, the frames each
# analog button has been down from +0x10 (A, B, X, Y first) and each
# digital button's from +0x18 (d-pad up, down, left, right, start, back).
# input_read_gamepads adds one a read while the button is down and clears it
# when it is up; an analog button's count follows its state one read late.
INPUT = "g_input_globals"
INPUT_STATES = 0x24
INPUT_STATE_SIZE = 0x48
INPUT_PADS = 4
ANALOG_FRAMES = 0x10
BUTTON_FRAMES = 0x18
# every button a script can press, in the order the game counts them
READ_BUTTONS = dict([(name, ANALOG_FRAMES + i) for i, name in enumerate((
    "a-button", "b-button", "x-button", "y-button", "black-button", "white-button", "left-trigger",
    "right-trigger"))] + [(name, BUTTON_FRAMES + i) for i, name in enumerate((
        "dpad-up", "dpad-down", "dpad-left", "dpad-right", "start-button", "back-button", "left-thumb",
        "right-thumb"))])
DPAD = ("dpad-up", "dpad-down", "dpad-left", "dpad-right")
# the gate's margin after the latest moment the script can let go
GATE_MARGIN = 0.1

# the run settings a script's '# menus:' line may give (the number of
# values each takes); --game-start and --preferences are the runner's own
# (below), the others go to port/play/run.py
SCRIPT_OPTIONS = {"--seconds": 1, "--tag": 1, "--env": 1, "--link-arg": 1, "--graphics": 1,
                  "--port-opt": 1, "--sample": 1, "--every": 1, "--online-loopback": 1, "--cache": 1,
                  "--game-start": 0, "--preferences": 1, "--ends": 1, "--saves": 1, "--saves-new": 1,
                  "--saves-harm": 1, "--saves-given": 1, "--campaign": 0}
# Saves kept from one run to the next: a script's --saves NAME
# gives its run the two drives the game keeps saves on (u: and t:) in
# build/menus/saves/NAME (NAME-windows for the Windows program); --saves-new
# NAME does the same and begins with them empty. So a path that changes
# settings is followed by one that starts the game again on what it saved.
# --saves-harm KIND beside --saves NAME: the run gets a copy of
# them with the newest save damaged (saves.py's HARMS), in NAME-KIND.
# --saves-given NAME: no path makes the saves in NAME, a player's own or
# port/play's (its --keep-saves) were laid there; both programs' runs get a
# fresh copy of them, in NAME-given.
SAVES = "saves"
SAVES_DRIVES = ("u", "t")
# The screen on top when a path's run ends (--ends SCREEN, or any): what the
# last press opened, which no later press names. Every path comes back to the
# main menu, so only a script that ends elsewhere, or that cannot say where,
# gives it. A path that ends by leaving the game for the console's dashboard
# gives --ends dashboard:REASON, the reason the game asks with:
# the port has no dashboard, so its program ends there with status 0.
ENDS = 0x6
ENDS_DASHBOARD = "dashboard:"
# A game start: a script whose settings line gives --game-start
# starts a game from a lobby on purpose (split screen or system link, never
# the campaign), so the guard there stops the run only at a campaign screen,
# not at the lobby's start; its in-game steps count from the game's level
# (the runtime's 'level mark', then '+SECONDS'). Such a run wants port/play's
# --cache (the game's map copies kept from run to run, so the lobby's wait
# for them is short after the first) and the player's executable for the
# physics library's start-up values (port/play's --xbe, which it takes from
# HALO2_PORT_XBE: the runner passes the environment on and never names it).
GAME_START = "--game-start"
# --campaign beside it: the script goes through the campaign's menus on
# purpose, so nothing stops its run.
CAMPAIGN = "--campaign"
# The game's time globals (g_game_time_globals points to them, include/globals.h):
# their first byte is set while a level runs, and the long at +8 counts the
# level's ticks from 0. The runner reads the tick for its finish countdown
# lines (read_facts), not for a level's start, which the runtime counts.
TIME_GLOBALS = "g_game_time_globals"
FILM = showing.FILM
TIME_ACTIVE = 0x0
TIME_TICK = 0x8
# A game-start script's 'level mark' is the runtime's own: it counts a level
# whose end and next start both fall between two of its looks (the tick count
# gone back to no more than the game can have run since the last look), which
# is the case of every game start from a lobby, so the script goes to port/play
# whole and the runtime makes the mark and the '+SECONDS' steps after it. The runner
# checks that the tree's runtime has the count (RUNTIME_LEVEL_COUNT is a
# phrase of its log line) and refuses a game-start script without it; the
# table gives the runtime's level lines (port/play's report keeps them).
RUNTIME_LEVEL_COUNT = "the last level's end not seen"
RUNTIME_LEVEL_RE = re.compile(r"^(?P<own>[\d.]+) s: level (?P<level>\d+) began \((?P<how>.*)\) "
                              r"\(at (?P<run>[\d.]+) s of the run\)$")
DEFAULTS = {"seconds": 300.0, "tag": "menus", "sample": 2.0, "every": 3.0}
# the gate needs a d-pad hold the game reads at least once: longer than the
# slowest menu frame of a loaded machine (7 s)
GATED_DPAD_HOLD = 6.0

# A line port/play/run.py's reader cannot read but the runtime can: a tap (TIME
# tap BUTTON, while port/play's reader knows no tap) or a step of another
# gamepad (TIME pad N ACTION ..., while the reader knows no pad word). The
# runner hands port/play a copy with such lines turned into comments and the
# runtime's followed file, and appends the lines once the game runs, so their
# TIME is seconds after the script's start (a '+' time would count from the
# append; a tap is one read, so a time in reads is not needed). A form
# port/play's reader knows goes to it as it is (reader_knows).
HELD_RE = re.compile(r"^\s*(?P<time>\S+)\s+(?P<pad>pad\s+(?P<n>\S+)\s+)?(?P<action>[^\s#]+)(?P<rest>[^#]*)"
                     r"(?:#(?P<note>.*))?$")
HELD_COMMENT = "# held back, appended by port/menus/run.py once the game runs: "
# a sample line of each form, for the test of what port/play's reader knows
FORMS = {"tap": "1 tap a-button", "pad": "1 pad 2 press a-button 8"}
HELD_ACTIONS = ("press", "down", "up", "tap", "stick", "release", "unplug", "plug", "mark")
PADS = 4
# the runtime's log names a step of another pad "pad N: WHAT"
PAD_PREFIX_RE = re.compile(r"^pad (?P<n>[1-4]): (?P<what>.*)$")
# the runtime source's mark of the pad word
RUNTIME_SCRIPT = os.path.join(ROOT, "port", "runtime", "gamepad_script.c")
RUNTIME_PAD_MARK = '"pad"'
FOLLOW_ENV = "HALO2_PORT_GAMEPAD_SCRIPT_FOLLOW=1"
# --draw-frames: port/graphics' setting for which frames are drawn
# (port/graphics/README.md, "One frame in N drawn"), and the longest time
# between two drawn frames the runner takes
DRAW_FRAMES, DRAW_FRAMES_MOST = "HALO2_PORT_DRAW_FRAMES", 5.0

# a step's comment names the screen that should be on top when it comes and
# can name the row that should have the focus there and the rows of
# its list ('[0x6 4/5]': row 4 of 5; '?' for one the script cannot know)
NOTE_RE = re.compile(r"\[(?P<id>0x[0-9a-fA-F]+|\d+|any)(?: (?P<row>\d+|\?)/(?P<rows>\d+|\?))?\]")

# The row that has the focus, read with the screens: each window
# keeps the widget its input goes to (c_window_channel::focus, 0x2c past its
# current screen), and a widget is in the focus when that widget or one of its
# parents is it (c_ui_widget::has_focus_in_subtree). A menu's rows are the used
# entries of its list's data (c_ui_item_list::data, a record pool: the bits
# of its bitmap below its high water index), and a list item (widget type 2)
# holds the datum it shows (c_ui_list_entry::datum_index), so the focused item's
# datum says which row it is, also on a list longer than its screen, whose
# items stay where they are while their data move. Buttons (type 3) have no
# data: their row is their place among their sibling buttons. Offsets of the
# console's layout (test.py checks them with clang).
WINDOW_FOCUS = 0x2c
WIDGET_TYPE = 0x4
WIDGET_PARENT = 0x10
WIDGET_CHILD = 0x14
WIDGET_NEXT = 0x18
WIDGET_ITEM = 2
WIDGET_BUTTON = 3
WIDGET_DEPTH = 16
WIDGETS_MAX = 256
LIST_DATA = 0x70
ITEM_DATUM = 0x70
POOL_MAXIMUM = 0x20
POOL_SIZE = 0x24
POOL_HIGH_WATER = 0x38
POOL_DATA = 0x44
POOL_BITMAP = 0x48
# (the longest list a menu makes has room for 0x1066 rows, the variants';
# the profiles' has 0x1001)
POOL_ROWS_MAX = 0x2000
# a list being built again cannot be read for a moment, which leaves the last
# reading standing; one that cannot be read this many seconds has no row
ROW_LOST_AFTER = 1.0
# After the game read a d-pad press, the row is read with every look at the
# button counts for this many seconds, not every tenth of a second only: a
# press that comes a frame or two after the move (a slow frame puts the two
# reads together) would else be held to the row from before it.
CLOSER_LOOKS = 1.0

# The campaign's screens (port/play plays the campaign): the guard stops a run as soon as
# one of them opens, so a d-pad move that lands on the main menu's campaign
# entry can never go on to the level select. Ids as the game source gives
# them (main_menu_list_choose_campaign loads campaign_options_dialog_load's screen, 0xda).
GUARD_SCREENS = {0xda: "campaign options", 0xd1: "campaign options", 0xb: "level select", 0xc: "difficulty"}

# A lobby's start: the guard also stops a run the moment
# a game start is asked for, so a press that lands on a lobby's start entry
# never reaches a level. A on the lobby's first entry
# (c_session_lobby_screen::handle_lobby_choice, src/network_session_screens.cpp)
# goes through session_lobby_start_countdown and network_session_start_countdown, which
# on the host sets the session's countdown flag at once
# (network_session_set_countdown, src/network_session_host_and_peers.cpp); the countdown
# runs 10 s or more, and the map copies after it, before the game starts.
# The session manager (g_session_lifecycle_state, s_session_states,
# include/party_and_match_sessions.h) holds its state (network_session_manager_current_state: 0 none, 1 pre
# game, 2 start game, 3 in game, 4 post game, 5 joining, 6 matchmaking, 7
# start match, 8 in match, 9 post match) and its current session
# (c_network_game_session, include/network_session_records.h: its state, live from 3 to 8, and
# the countdown flag at +0x49a8). Offsets of the console's layout (test.py
# checks them with clang).
SESSION_MANAGER = "g_session_lifecycle_state"
MANAGER_INITIALIZED = 0x0
MANAGER_STATE = 0x4
MANAGER_SESSION = 0x34
SESSION_STATE = 0x741c
SESSION_COUNTDOWN = 0x49a8
# the session's membership (c_network_game_session::member_count, ::player_count;
# network_session_get_membership): the machines and the players in it
SESSION_MEMBERS = 0x54
SESSION_PLAYERS = 0x1118
SESSION_LIVE = range(3, 9)
START_STATES = {2: "start game", 3: "in game", 7: "start match", 8: "in match"}

# The four local player slots (g_player_slots, s_player_slot_view in
# include/player_slots.h, one per controller, 0xc70 bytes apart): the
# signed-in bit (bit 4 of the flags at +0) and the profile's saved game
# file handle (+0x1f8; saved_game_list_by_type builds a saved profile's from the
# cache's generation, the file's number, its memory unit and its type,
# with bit 21 set for a built-in one). A profile choice lists the saved
# profiles whose handle no signed-in slot holds
# (player_slot_profile_in_use, profile_list_rebuild), so the
# runner reads the slots with the session manager and a table says which
# profile handle each pad holds. With it, the slot's network session user
# (+0x4, NONE for none: player_slot_sign_out clears that user when the slot
# signs out) and the controller its sign-in profile object names (+0x208,
# s_player_slot_profile::player, set by initialize; sign_out signs that
# controller's slot out). Offsets of the console's layout (test.py checks
# them with clang).
PLAYER_SLOTS = "g_player_slots"
SLOT_SIZE = 0xc70
SLOT_FLAGS = 0x0
SLOT_SIGNED_IN = 1 << 4
SLOT_SESSION_USER = 0x4
SLOT_PROFILE = 0x1f8
SLOT_OWNER = 0x208
SLOT_COUNT = 4

# The saves on the run's writable drives: port/runtime keeps each save
# (a profile, a game variant) in a folder of its own on a drive folder of
# the scratch root, with the save's name in a file of this name
# (port/runtime/console.c), so the runner counts those folders once a
# second: making a profile adds one and deleting it takes one away. Only
# the count is kept, never a name or a file's contents.
SAVE_NAME_FILE = "savename.port"
SAVES_EVERY = 1.0

# What the game holds about a game's teams, read with the
# screens and kept at each change (read_facts):
# - the session's game variant (c_network_game_session::multiplayer_rules, an s_game_variant
#   of include/game_variant_validation.h, which network_session_interface_get_game_variant
#   hands the menus): its game engine (+0x44, 1 to 9) and three bits of its
#   flags at +0x48: bit 0 teams on, bit 5 the "no team" entry of the change
#   teams list, bit 6 team changes allowed. The pause list offers change
#   teams (0xc6) only when (bit 0 or bit 5) and bit 6 are set while the
#   session manager's state is 1, 3 or 5 (mp_pause_game_can_change_teams,
#   src/mp_pause_game.cpp; session_lobby_is_custom_game), and every engine's default
#   variant clears bits 5 and 6 (variant_defaults_initialize). The variant
#   settings write bit 6 as setting 0x16 and bit 5 as 0xd (g_game_variant_fields_table's
#   descriptors, src/game_variant_fields.cpp: game_variant_team_switching_field, game_variant_optional_team_field).
# - each signed-in player slot's team (+0x1fc) and handicap (+0x200, 0 to 3:
#   c_handicap_settings_edit_list::handle_item), which player_slot_send_session_record sends
#   to the session with the player's other properties;
# - the finish countdown (g_current_game, s_current_game in include/globals.h:
#   the flag at +0x1128 and the ticks left at +0x112c), which
#   game_finish_countdown_start sets to 7 s of ticks when a round ends
#   (game_engine_win_round), for one from game_engine_check_round_survivors when fewer than two
#   players are left in a game more than one began (game_engine_find_last_side_in_play);
# - the game options' rows: a lobby's game options (0xde) and a variant's
#   option categories (0xdd) list one row per setting of their category's
#   option list (c_variant_category_options_list::attach_items: the list at +0x614 of the screen, so its
#   category at +0xc9c and the option list's pointer at +0xca0; the list's
#   count at +8 and its references at +0xc, 8 bytes each, the tag index at
#   +4; the setting's descriptor is that tag's data (g_tag_instances, 16 bytes a tag,
#   the data pointer at +8), whose first long is the setting's index), so the
#   runner keeps each row's setting index (a number, never a name);
# - the saved game cache's built-in files (g_saved_game_storage_cache, s_saved_game_storage_cache
#   in include/saved_game_storage.h: the count at +0, the files from +4,
#   0x1e4 bytes each, the file type at +0 and the variant from +4), read every
#   few seconds: each built-in variant's file type, engine and the three bits.
SESSION_VARIANT = 0x4db0
VARIANT_ENGINE = 0x44
VARIANT_FLAGS = 0x48
VARIANT_BITS = ((0, "teams"), (5, "no-team entry"), (6, "team changes"))
VARIANT_BIT_MASK = 0x61
SLOT_TEAM = 0x1fc
SLOT_HANDICAP = 0x200
GAME_OPTIONS = "g_current_game"
FINISH_FLAG = 0x1128
FINISH_TICKS = 0x112c
OPTION_SCREENS = (0xdd, 0xde)
OPTION_CATEGORY = 0xc9c
OPTION_LIST = 0xca0
OPTION_LIST_COUNT = 0x8
OPTION_LIST_REFS = 0xc
OPTION_REF_SIZE = 8
OPTION_REF_INDEX = 4
OPTION_ROWS_MAX = 32
TAGS = "g_tag_instances"
TAG_SIZE = 0x10
TAG_DATA = 0x8
SAVED_CACHE = "g_saved_game_storage_cache"
BUILTIN_COUNT = 0x0
BUILTIN_FILES = 0x4
BUILTIN_SIZE = 0x1e4
BUILTIN_DATA = 0x4
BUILTIN_MAX = 101
BUILTINS_EVERY = 5.0
# The session's player records: c_network_game_session::player_mask
# (+0x111c, a bit per record in use) and ::players (+0x1120, 16 records of
# 0x13c bytes, s_network_session_player in include/network_session_records.h): the
# member (machine) the player is on (+0xc), its slot on that machine
# (+0x10), and two property blocks of 0x90 bytes (s_player_properties: the
# team a char at +0x7c, NONE for no team, and the handicap the byte at
# +0x7d). The block at +0x18 is what the player's own copy asked for
# (network_session_player_set_properties, from player_slot_send_session_record's record of
# the slot); the block at +0xa8 is what the host set
# (network_session_host_set_player_properties from
# network_session_interface_update_player_properties, src/session_local_users.cpp:
# in a custom game the team asked for, held to 0 to 7 when the variant has
# teams, NONE kept, the record's index when it has none; the handicap as
# asked), which every copy gets with the membership and the game's voice
# reads the teams from. With them, the member this copy is
# (c_network_game_session::local_member_index, +0x72d8: a copy adds its own players on
# that member, network_session_add_local_player's caller in
# src/network_session_host_and_peers.cpp) and the host's (::host_member_index, +0x40: a leaving
# copy sends its leave there, and network_session_become_host keeps it as the previous
# host before a copy that takes the session over sets it to its own
# member), so a table can say which records are its own players' and which
# the host's. The two field names read the other way round: taken so, a
# guest's table would mark the host's record as its own. Offsets of the
# console's layout (test.py checks them).
SESSION_OWN_MEMBER = 0x72d8
SESSION_HOST_MEMBER = 0x40
# The session's leader: the member whose copy may end the game
# (the pause list's end game, network_session_manager_is_leader in src/network_session_leader_query.cpp:
# local_member_index == leader_index), takes the post-game statistics' B back to its
# lobby and may boot a player (network_session_interface_delegate_leader in
# src/session_local_users.cpp) (c_network_game_session::leader_index, +0x50; removing the
# leader's member makes member 0 the leader, src/network_session_host_and_peers.cpp). It is
# not always the host's member: when a host quits with two guests in, the
# first guest may take the session over and hand the host's part on to the
# other at once, keeping the lead, so a table marks the leader's records
# apart ('l').
SESSION_LEADER_MEMBER = 0x50
SESSION_PLAYER_MASK = 0x111c
SESSION_PLAYER_RECORDS = 0x1120
PLAYER_RECORD_SIZE = 0x13c
PLAYER_RECORD_COUNT = 16
PLAYER_RECORD_MEMBER = 0xc
PLAYER_RECORD_SLOT = 0x10
PLAYER_RECORD_ASKED = 0x18
PLAYER_RECORD_SET = 0xa8
PROPERTIES_TEAM = 0x7c
PROPERTIES_HANDICAP = 0x7d
# The variant the settings edit: the settings' variant list
# copies the variant picked, or a new one's defaults, into the window
# manager's own variant (c_window_manager::edited_variant in
# include/window_channels.h, at +0xf08 of g_window_manager;
# c_saved_variant_menu::handle_item in src/variant_selection_screens.cpp), and the editing
# screens' settings read and write it there (variant_settings_get_variant in
# src/profile_and_variant_screens.cpp: a lobby's game options take the session's variant
# instead). The runner reads its engine and the three bits while a variant
# editing screen (0xb2), one of its categories (0xdd) or a setting's values
# (0xdf) is on top of a window and no session is live, so a table shows a
# setting's A change the bit it stands for.
EDITED_VARIANT = 0xf08
EDIT_SCREENS = (0xb2, 0xdd, 0xdf)

# Every frame (--every-frame): the graphics device writes each presented
# frame to the frame file on the presenting thread (port/graphics'
# graphics_target.c: HALO2_PORT_FRAME_FILE_THREAD=0 and
# HALO2_PORT_FRAME_FILE_SECONDS=0), and the runner reads each new one
# while the run goes, keeping its number, second, pixels not black and a
# checksum only (no picture). The picture is renamed into place before its
# note, so a picture not newer than the note that names it is that frame's.
# A menu frame with the 3D backdrop has more than BACKDROP_LIT of its
# 640 x 480 pixels lit, from BACKDROP_FROM seconds of the run on.
EVERY_FRAME_ENV = ("HALO2_PORT_FRAME_FILE_THREAD=0", "HALO2_PORT_FRAME_FILE_SECONDS=0")
FRAMES_EVERY = 0.03
BACKDROP_LIT = 290000
NEAR_BLACK_LIT = 1000
BACKDROP_FROM = 12.0


def count_saves(root):
    """The save folders under a scratch root (ROOT/drive/folder holding the
    runtime's save name file); None when the root is not there."""
    if not root or not os.path.isdir(root):
        return None
    n = 0
    try:
        drives = os.listdir(root)
    except OSError:
        return None
    for drive in drives:
        folder = os.path.join(root, drive)
        if not os.path.isdir(folder):
            continue
        try:
            names = os.listdir(folder)
        except OSError:
            continue
        for name in names:
            if os.path.isfile(os.path.join(folder, name, SAVE_NAME_FILE)):
                n += 1
    return n


def saves_at(saves, second):
    """The save count read last at or before SECOND (None before the first)."""
    found = None
    for at, n in saves or ():
        if at <= second:
            found = n
        else:
            break
    return found


def frame_counts(data):
    """A frame file's counts (a 32-bit BMP, as port/graphics writes it):
    {pixels, lit (pixels not black), crc (of the pixel bytes)}; None when
    DATA is not such a picture."""
    if len(data) < 54 or data[:2] != b"BM":
        return None
    offset = struct.unpack_from("<I", data, 10)[0]
    width, height = struct.unpack_from("<ii", data, 18)
    bits = struct.unpack_from("<H", data, 28)[0]
    n = width * abs(height)
    if bits != 32 or n <= 0 or len(data) < offset + 4 * n:
        return None
    px = data[offset:offset + 4 * n]
    # a pixel is black when its blue, green and red bytes are all 0: OR the
    # three byte planes as numbers and count the zero bytes left
    lit = int.from_bytes(px[0::4], "little") | int.from_bytes(px[1::4], "little") | \
        int.from_bytes(px[2::4], "little")
    return {"pixels": n, "lit": n - lit.to_bytes(n, "little").count(0),
            "crc": "%08x" % (zlib.crc32(px) & 0xffffffff)}


def note_frame(path):
    """The frame number in the frame file's note (a 'frame' line), or None."""
    try:
        with open(path) as f:
            for line in f:
                key, _, value = line.rstrip("\n").partition("\t")
                if key == "frame":
                    return int(value)
    except (OSError, ValueError):
        return None
    return None


class FrameReader:
    """Reads each new frame of a run's frame file (--every-frame) while the
    run goes: [second, number, lit, pixels, crc] per frame, the picture
    itself never kept. A frame is taken when its note names a new number
    and the picture read is not newer than that note (port/graphics renames
    the picture into place before it writes the note)."""

    def __init__(self, frame_file, since):
        self.frame_file = frame_file
        self.note = frame_file + ".txt"
        self.since = since
        self.last_mtime = None
        self.last_number = None
        self.frames = []

    def poll(self, second):
        try:
            note_mtime = os.stat(self.note).st_mtime_ns
        except OSError:
            return
        if note_mtime == self.last_mtime or note_mtime < self.since * 1e9:
            return
        number = note_frame(self.note)
        if number is None or number == self.last_number:
            self.last_mtime = note_mtime
            return
        try:
            with open(self.frame_file, "rb") as f:
                picture_mtime = os.fstat(f.fileno()).st_mtime_ns
                data = f.read()
            again = os.stat(self.note).st_mtime_ns
        except OSError:
            return
        if again != note_mtime or picture_mtime > note_mtime:
            return  # a newer frame came meanwhile: the next poll takes it
        counts = frame_counts(data)
        self.last_mtime = note_mtime
        self.last_number = number
        if counts is not None:
            self.frames.append([second, number, counts["lit"], counts["pixels"], counts["crc"]])


def every_frame_summary(frames, after=BACKDROP_FROM):
    """What the frames read with --every-frame show: frames read, the
    numbers missed between the first and the last, and from AFTER seconds
    on the frames with and without the 3D backdrop by the number's parity,
    the near-black ones, and each frame without the backdrop."""
    if not frames:
        return None
    numbers = sorted(set(f[1] for f in frames))
    missed = numbers[-1] - numbers[0] + 1 - len(numbers)
    late = [f for f in frames if f[0] >= after]
    parity = {"even": [0, 0, 0], "odd": [0, 0, 0]}
    without = []
    for f in late:
        kind = 0 if f[2] > BACKDROP_LIT else (2 if f[2] < NEAR_BLACK_LIT else 1)
        parity["odd" if f[1] % 2 else "even"][kind] += 1
        if kind:
            without.append(f)
    return {"read": len(frames), "first": numbers[0], "last": numbers[-1], "missed": missed,
            "from": after, "parity": parity, "without": without}


def load_play_run(path=PLAY_RUN):
    """port/play/run.py as a module (its script reader and frame counts)."""
    spec = importlib.util.spec_from_file_location("port_play_run", path)
    module = importlib.util.module_from_spec(spec)
    sys.dont_write_bytecode = True
    spec.loader.exec_module(module)
    return module


# ---------------------------------------------------------------- scripts

def script_settings(path):
    """A script's own run settings: (dict of option -> list of values,
    problems). The line is '# menus: OPTION VALUE ...'."""
    found, problems = {}, []
    with open(path) as f:
        for number, raw in enumerate(f, 1):
            text = raw.strip()
            if not text.startswith("# menus:"):
                continue
            try:
                words = shlex.split(text[len("# menus:"):])
            except ValueError as e:
                problems.append((number, "the settings line does not read: %s" % e))
                continue
            i = 0
            while i < len(words):
                word = words[i]
                name, eq, value = word.partition("=")
                if name in SCRIPT_OPTIONS and SCRIPT_OPTIONS[name] == 0:
                    if eq:
                        problems.append((number, "%s takes no value" % name))
                    found.setdefault(name, []).append("")
                    i += 1
                    continue
                if name not in SCRIPT_OPTIONS:
                    problems.append((number, "a setting this runner does not pass on: %s" % name))
                    i += 1
                    if not eq and i < len(words) and not words[i].startswith("--"):
                        i += 1  # its value
                    continue
                if not eq:
                    if i + 1 >= len(words):
                        problems.append((number, "%s needs a value" % name))
                        break
                    value = words[i + 1]
                    i += 1
                found.setdefault(name, []).append(value)
                i += 1
    return found, problems


def expected_screen(note):
    """The screen id a step's comment names in brackets: a number, 'any',
    or None when the comment names none."""
    m = NOTE_RE.search(note or "")
    if not m:
        return None
    if m.group("id") == "any":
        return "any"
    return int(m.group("id"), 0)


def expected_row(note):
    """The [row, rows] a step's comment names after the screen id, each None
    for '?', or None when the comment names no row."""
    m = NOTE_RE.search(note or "")
    if not m or m.group("row") is None:
        return None
    return [None if m.group(g) == "?" else int(m.group(g)) for g in ("row", "rows")]


def reader_knows(play, form):
    """Whether port/play/run.py's reader (PLAY) reads a line of FORM
    ('tap' or 'pad', FORMS) with no problem: such lines go to it as they
    are, the others are held back (split_held)."""
    known = play.__dict__.setdefault("_menus_forms", {})
    if form not in known:
        fd, tmp = tempfile.mkstemp(suffix=".txt", prefix="menus-form-")
        try:
            with os.fdopen(fd, "w") as f:
                f.write(FORMS[form] + "\n")
            steps, problems = play.read_script(tmp)
            known[form] = bool(steps) and not problems
        finally:
            os.unlink(tmp)
    return known[form]


def pad_of(raw):
    """The gamepad (1 to 4) a script line gives its step to: its pad word's
    number, else 1."""
    m = HELD_RE.match(raw or "")
    if m and m.group("pad") and m.group("n").isdigit():
        return int(m.group("n"))
    return 1


def held_step(number, m, buttons):
    """A held-back line's step (HELD_RE's match M of line NUMBER) read the
    way the runtime reads it (port/runtime's gamepad script), or None and
    the problem."""
    word = m.group("time")
    try:
        at = float(word)
        if word.startswith("+") or not at >= 0 or at == float("inf"):
            raise ValueError
    except ValueError:
        return None, ("a held-back line's time is not seconds after the script's start (the runner appends it "
                      "once the game runs: no '+' or reads)")
    pad = 1
    if m.group("pad") or m.group("action") == "pad":
        n = m.group("n") or ""
        if not m.group("pad") or not n.isdigit() or not 1 <= int(n) <= PADS:
            return None, "pad takes a number from 1 to 4 and an action"
        pad = int(n)
    action, rest = m.group("action"), m.group("rest").split()
    bad = None
    if action not in HELD_ACTIONS:
        bad = "no action the runtime knows"
    elif action in ("press", "down"):
        if not rest or rest[0] not in buttons or len(rest) > 2:
            bad = "a button the game does not name" if action == "down" or len(rest) <= 2 else \
                "a press takes a button and a hold time"
        elif len(rest) == 2:
            try:
                amount = float(rest[1])
                if (action == "press" and not amount > 0) or (action == "down" and not 0 <= amount <= 1):
                    bad = "a hold time or amount out of its range"
            except ValueError:
                bad = "an amount that is not a number (a held-back press's hold is seconds)"
    elif action in ("up", "tap"):
        if len(rest) != 1 or rest[0] not in buttons:
            bad = "a tap takes one button the game names" if action == "tap" else "a button the game does not name"
    elif action == "stick":
        if len(rest) != 3 or rest[0] not in ("left", "right"):
            bad = "a stick step needs left or right and two positions"
        else:
            try:
                if any(not abs(float(v)) <= 1 for v in rest[1:]):
                    bad = "a stick position outside -1 to 1"
            except ValueError:
                bad = "a stick position that is not a number"
    elif rest:
        bad = "words after an action that takes none"
    if bad:
        return None, bad
    return {"line": number, "time": at, "clock": "seconds", "action": action, "words": rest, "pad": pad,
            "note": (m.group("note") or "").strip(), "text": m.group(0).strip()}, None


def split_held(path, play):
    """A script's lines with every line port/play's reader (PLAY) cannot
    read turned into a comment (a tap while it knows no tap, a pad word
    while it knows none), those lines as steps ({line, time, action, words,
    pad, note, text}), and their problems."""
    with open(path) as f:
        lines = f.read().splitlines()
    knows_tap, knows_pad = reader_knows(play, "tap"), reader_knows(play, "pad")
    held, problems, out = [], [], []
    for number, raw in enumerate(lines, 1):
        m = HELD_RE.match(raw)
        if m and not raw.lstrip().startswith("#"):
            is_pad = bool(m.group("pad")) or m.group("action") == "pad"
            if (is_pad and not knows_pad) or (m.group("action") == "tap" and not is_pad and not knows_tap):
                out.append(HELD_COMMENT + raw.strip())
                step, why = held_step(number, m, play.BUTTONS)
                if why:
                    problems.append((number, why))
                else:
                    held.append(step)
                continue
        out.append(raw)
    return out, held, problems


def read_steps(play, path):
    """A script's steps and problems: the lines port/play/run.py's reader
    knows read by it (on a copy with the others as comments, line for
    line), the others here (split_held). Each step has its pad (1 to 4)."""
    with open(path) as f:
        raw = f.read().splitlines()
    out, held, problems = split_held(path, play)
    if not held and not problems:
        steps, more = play.read_script(path)
    else:
        fd, tmp = tempfile.mkstemp(suffix=".txt", prefix="menus-steps-")
        try:
            with os.fdopen(fd, "w") as f:
                f.write("\n".join(out) + "\n")
            steps, more = play.read_script(tmp)
        finally:
            os.unlink(tmp)
    steps = [dict(s) for s in steps]
    for s in steps:
        if "pad" not in s:
            s["pad"] = pad_of(raw[s["line"] - 1]) if 0 < s["line"] <= len(raw) else 1
    steps = sorted(steps + held, key=lambda s: s["line"])
    return steps, list(problems) + list(more)


def play_copy(path, play, out_dir, write=True):
    """The script as port/play/run.py gets it: when its reader reads every
    line, the script itself and nothing held back; else a copy in OUT_DIR
    with the held-back lines as comments (line for line), and those lines,
    which the runner appends once the game runs, with the copy's line
    number each will have ({copy line: script line}). Without WRITE (a dry
    run) the copy is named, not written: a run in progress may be following
    the copy of the same name."""
    out, held, _ = split_held(path, play)
    if not held:
        return os.path.abspath(path), [], {}
    copy = os.path.abspath(os.path.join(out_dir, os.path.basename(path)))
    if write:
        os.makedirs(out_dir, exist_ok=True)
        with open(copy, "w") as f:
            f.write("\n".join(out) + "\n")
    lines = ["%s\n" % t["text"] for t in held]
    line_map = dict((len(out) + i + 1, t["line"]) for i, t in enumerate(held))
    return copy, lines, line_map


def runtime_knows_pad(path=RUNTIME_SCRIPT):
    """Whether the tree's runtime reads the pad word (its gamepad script's
    source names it), or None when there is no source to look at."""
    try:
        with open(path) as f:
            return RUNTIME_PAD_MARK in f.read()
    except OSError:
        return None


def runtime_counts_levels(path=RUNTIME_SCRIPT):
    """Whether the tree's runtime counts a level whose start came between
    two of its looks (its source has the log line's phrase), or None when there
    is no source to look at."""
    try:
        with open(path) as f:
            return RUNTIME_LEVEL_COUNT in f.read()
    except OSError:
        return None


def runtime_levels(report):
    """The runtime's own level starts in port/play's report: [[run second,
    level, how]], HOW "seen" when the runtime saw the time globals set up
    after none ran, "tick back" when it counted the level by the tick count
    gone back (the last level's end not seen)."""
    out = []
    for p in report.get("summary", {}).get("gamepad", []):
        m = RUNTIME_LEVEL_RE.match(p.get("what", "")) if "line" not in p else None
        if m:
            out.append([float(m.group("run")), int(m.group("level")),
                        "tick back" if RUNTIME_LEVEL_COUNT in m.group("how") else "seen"])
    return out


def mark_made(report):
    """The runtime's making of the script's 'level mark' in port/play's
    report: {line, run second, level, tick}, or None when it was not made."""
    for p in report.get("summary", {}).get("gamepad", []):
        if "line" in p and report_pad(p)[1] == "mark" and p.get("run second") is not None:
            return {"line": p["line"], "run second": p["run second"], "level": p.get("level"),
                    "tick": p.get("tick")}
    return None


def level_mark_words(runtime, mark, after):
    """The table's line on a game-start script's steps in the game: when
    the runtime made the level mark and how it counted that level. AFTER is
    the count of steps after the mark."""
    if not mark:
        return "on the runtime's own level mark, which was not made (%d steps after it; the runtime's level " \
               "starts: %s)" % (after, ", ".join("%.1f s: level %d" % (at, n) for at, n, _ in runtime) or "none")
    text = "on the runtime's own level mark (line %d), made at %.1f s of the run" % (mark["line"], mark["run second"])
    if mark.get("level") is not None:
        text += " at level %d's tick %s" % (mark["level"], mark.get("tick"))
        how = next((h for at, n, h in runtime if n == mark["level"]), None)
        if how:
            text += " (the runtime counted that level %s)" % (
                "by its tick count gone back, the last level's end not seen" if how == "tick back"
                else "when it saw the time globals set up")
    return text


LEVEL_LINE_RE = re.compile(r"^\s*(?P<time>level\d*|\+?[0-9.]+[rt]?)\s+(?:pad\s+\d+\s+)?(?P<action>\S+)")


def level_offsets(path):
    """A game-start script's steps in the game: {line: seconds after the
    level's start} for each step after a 'level mark' line whose time and
    the times of the lines between are '+SECONDS' (the in-game steps), and
    the line of that mark (None when there is none). A step on another
    clock after the mark ends the counting (its seconds are the run's)."""
    offsets, mark, total = {}, None, None
    with open(path) as f:
        for number, raw in enumerate(f, 1):
            text = raw.split("#", 1)[0].strip()
            if not text:
                continue
            m = LEVEL_LINE_RE.match(text)
            if not m:
                continue
            word = m.group("time")
            if word.startswith("level"):
                mark, total = number, 0.0
                continue
            if total is None:
                continue
            if word.startswith("+") and word[-1] not in "rt":
                total += float(word[1:])
                offsets[number] = total
            else:
                total = None
    return offsets, mark


def check_script(play, path):
    """Everything wrong with a script: the runtime's format (port/play's
    reader, and this runner's for taps), a first comment line, a comment
    with a screen id on every step, time order, and the settings line."""
    steps, problems = read_steps(play, path)
    problems = list(problems)
    with open(path) as f:
        first = f.readline()
    if not first.startswith("#"):
        problems.append((1, "the first line is not a comment saying what the script is for"))
    last = -1.0
    for s in steps:
        if not s["note"]:
            problems.append((s["line"], "a step with no comment naming its screen"))
        elif expected_screen(s["note"]) is None:
            problems.append((s["line"], "a step whose comment gives no screen id in brackets"))
        if s["time"] is None:
            continue  # a +TIME after a line on another clock: only the run knows it
        if s["time"] < last:
            problems.append((s["line"], "a step before the step above it"))
        last = s["time"]
    presses = [s for s in steps if s["action"] == "press"]
    if not presses or presses[0]["words"][0] != "start-button" or presses[0].get("pad", 1) != 1:
        problems.append((0, "the first press is not start (port/play's presses to the main menu)"))
    own, sp = script_settings(path)
    problems += sp
    for value in own.get("--preferences", []):
        if value not in PREFERENCES:
            problems.append((0, "--preferences takes %s, not %s" % (", ".join(PREFERENCES), value)))
    if "--preferences" in own and "--cache" not in own:
        problems.append((0, "--preferences goes with --cache (a run without one has a fresh z:)"))
    if CAMPAIGN in own and GAME_START not in own:
        problems.append((0, "--campaign goes with --game-start (its steps in the level count from its start)"))
    for value in own.get("--saves-harm", []):
        if value not in keeping.HARMS or "--saves" not in own:
            problems.append((0, "--saves-harm takes %s beside --saves, not %s" % (", ".join(sorted(keeping.HARMS)), value)))
    for value in own.get("--ends", []):
        if value != "any" and not NUMBER_RE.match(value) and not re.match(ENDS_DASHBOARD + r"\d+$", value):
            problems.append((0, "--ends takes a screen id, any or %sREASON, not %s" % (ENDS_DASHBOARD, value)))
    return steps, problems


DPAD_PRESS_RE = re.compile(r"^(\s*\S+\s+press\s+dpad-\w+\s+)([0-9.]+)")


def dpad_hold_copy(path, hold, out_dir):
    """A copy of the script in OUT_DIR, line for line, with each d-pad
    press's hold set to HOLD (the right hold depends on the machine's menu
    speed: a press must be read on one or two frames, README)."""
    os.makedirs(out_dir, exist_ok=True)
    copy = os.path.join(out_dir, os.path.basename(path))
    with open(path) as f:
        lines = f.readlines()
    with open(copy, "w") as f:
        for line in lines:
            f.write(DPAD_PRESS_RE.sub(lambda m: m.group(1) + ("%g" % hold).ljust(len(m.group(2))), line))
    return os.path.abspath(copy)


# --slack: the finish countdown (209 game ticks) and the joining
# screen over a system link level's first frames come at the machine's own
# speed: 17 to 20 s and 2 to 3 s of the run's clock at 6 to 12 frames a
# second, up to 108 s and 65 s at 1 to 2 and less. A game-start script's
# first press in a game and its B on the post-game statistics are written for
# the first, so a slow machine plays copies that wait longer before both
# (slack_copies). LEVEL_START_AFTER: a level begins about this long after the
# A on a lobby's start entry.
LEVEL_START_AFTER = 12.0


def slack_groups(paths, every=False):
    """The game-start scripts among PATHS (EVERY: all of them) that play
    together: scripts whose
    --online-loopback names the same bases, the n-th script of each base in
    one group (two pairs on one pair of tags run one after the other); a
    script with no base is a group of its own."""
    groups, order, seen = {}, [], {}
    for path in paths:
        own, _ = script_settings(path)
        if GAME_START not in own and not every:
            continue
        bases = own.get("--online-loopback", [""])[-1].split(",")
        if bases == [""]:
            key = (path,)
        else:
            nth = seen[bases[0]] = seen.get(bases[0], 0) + 1
            key = (nth,) + tuple(sorted(bases))
        if key not in groups:
            order.append(key)
        groups.setdefault(key, []).append(path)
    return [groups[key] for key in order]


def slack_moments(scripts):
    """Where a group waits for a game's start or end: SCRIPTS is a list of {"steps",
    "offsets"} (read_steps, level_offsets), one a copy. Each step's second is
    put on one clock, from the first game's level start: a step before a
    script's level mark has the run's second, a step after it counts from
    that copy's own level, which is a later one when the copy joined after
    the group's first A on a start entry. Returns the moments (each game's
    start, a late copy's own level, and the first B on the post-game
    statistics of each game, any copy's) and, for each script, its level's
    second and {line: second}."""
    def is_start(s):
        return (s["action"] in ("press", "tap") and s["words"][0] == "a-button" and expected_screen(s["note"]) == 0xe
                and "on the start entry" in s["note"])

    before = [s["time"] for x in scripts for s in x["steps"]
              if is_start(s) and s["line"] not in x["offsets"] and s["time"] is not None]
    if not before:
        return [], [(0.0, {}) for _ in scripts]
    zero = min(before) + LEVEL_START_AFTER
    starts = sorted([0.0] + [x["offsets"][s["line"]] + LEVEL_START_AFTER for x in scripts for s in x["steps"]
                             if is_start(s) and s["line"] in x["offsets"]])
    clocks, ends = [], []
    for late in (False, True):              # the copies in from the first game on, then the later ones
        for i, x in enumerate(scripts):
            joins = [s["time"] - zero for s in x["steps"] if s["line"] not in x["offsets"] and s["time"] is not None
                     and s["action"] in ("press", "tap") and expected_screen(s["note"]) == 0xd and "joins" in s["note"]]
            joined = max(joins) if joins else None
            if (joined is not None and joined > -LEVEL_START_AFTER) != late:
                continue
            level = 0.0
            if late:
                over = [e for e in ends if e <= joined]
                later = [s for s in starts if s > joined]
                level = later[0] if over and later else joined + LEVEL_START_AFTER
            clock = dict((s["line"], level + x["offsets"][s["line"]] if s["line"] in x["offsets"]
                          else s["time"] - zero) for s in x["steps"]
                         if s["line"] in x["offsets"] or s["time"] is not None)
            clocks.append((i, level, clock))
            ends += [clock[s["line"]] for s in x["steps"] if s["line"] in clock
                     and s["action"] in ("press", "tap") and expected_screen(s["note"]) == 0x10]
    moments = starts + sorted(set(level for _, level, _ in clocks) - set(starts))
    for i, start in enumerate(starts):
        until = starts[i + 1] if i + 1 < len(starts) else float("inf")
        inside = [e for e in ends if start <= e < until]
        if inside:
            moments.append(min(inside))
    return sorted(moments), [(level, clock) for _, level, clock in sorted(clocks, key=lambda c: c[0])]


def replace_text(path, text):
    """Write TEXT to PATH in one move, and not at all when it is there
    already: a run in progress may be reading the file of that name."""
    if os.path.exists(path):
        with open(path) as f:
            if f.read() == text:
                return
    fd, tmp = tempfile.mkstemp(dir=os.path.dirname(path) or ".", prefix="menus-")
    with os.fdopen(fd, "w") as f:
        f.write(text)
    os.replace(tmp, path)


STEP_TIME_RE = re.compile(r"^(\s*)(\+?)([0-9.]+)(\s+)")


def slack_copies(play, paths, slack, out_dir):
    """Copies of the game-start scripts among PATHS in OUT_DIR, line for
    line, that wait SLACK seconds more after each game's start and for its
    end: in every script of a group each step at or after such a moment
    (slack_moments) comes SLACK later, so the copies keep their order, and
    the time limit grows by SLACK for each moment and once for a level that
    begins late. Returns {path: copy}."""
    os.makedirs(out_dir, exist_ok=True)
    made = {}
    for group in slack_groups(paths):
        scripts = [{"steps": read_steps(play, p)[0], "offsets": level_offsets(p)[0]} for p in group]
        moments, clocks = slack_moments(scripts)
        for path, x, (level, clock) in zip(group, scripts, clocks):
            more = {}
            for moment in moments:
                first = [n for n in sorted(x["offsets"]) if clock.get(n, -1.0) >= moment and level <= moment]
                if first:
                    more[first[0]] = more.get(first[0], 0.0) + slack
                for s in x["steps"]:        # the run's own seconds, before this copy's level
                    if s["line"] not in x["offsets"] and clock.get(s["line"], -1.0) >= moment:
                        more[s["line"]] = more.get(s["line"], 0.0) + slack
            copy = os.path.join(out_dir, os.path.basename(path))
            with open(path) as f:
                lines = f.readlines()
            for i, line in enumerate(lines):
                if line.startswith("# menus:"):
                    lines[i] = re.sub(r"(--seconds[ =])([0-9.]+)", lambda m: "%s%g" % (
                        m.group(1), float(m.group(2)) + slack * (len(moments) + 1)), line)
                elif i + 1 in more:
                    m = STEP_TIME_RE.match(line)
                    word = "%s%g" % (m.group(2), float(m.group(3)) + more[i + 1])
                    room = len(m.group(2) + m.group(3) + m.group(4))
                    lines[i] = m.group(1) + word.ljust(room - 1) + " " + line[m.end():]
            replace_text(copy, "".join(lines))
            made[path] = os.path.abspath(copy)
    return made


# --pace: the waits between the scripts' presses are for a machine
# that draws a menu frame in 0.3 to 7 s. With most frames undrawn
# (--draw-frames) the game keeps about 30 a second, and most of a path's time
# is those waits. A copy at pace FACTOR has every wait and hold of the script
# times FACTOR, the same in every script, so the copies of a group keep their
# order and the presses, screens and rows are the script's own.
# PACE_HOLD: no hold gets shorter than this many seconds. PACE_ROOM: what a
# path's time limit keeps whatever the pace, for the waits that are the
# game's own (a countdown, a level's load, the finish countdown).
PACE_LEAST, PACE_HOLD, PACE_ROOM = 0.05, 2.0, 45.0
PACE_STEP_RE = re.compile(r"^(?P<at>\s*\+?)(?P<time>[0-9.]+)(?P<gap>\s+)(?P<pad>pad\s+\d+\s+)?"
                          r"(?P<action>[a-z]+)(?P<words>[^#\n]*?)(?P<room>[ \t]*)(?P<note>#.*)?$")
GAME_READING_RE = re.compile(r"\s*\+?[0-9][^#]*#.*\{game ")


def pace_line(line, pace):
    """A script's line at PACE: its time, and a press's hold, times PACE.
    A comment, a level mark and a time in the game's reads or ticks stay."""
    m = PACE_STEP_RE.match(line.rstrip("\n"))
    if not m or line.lstrip().startswith("#"):
        return line
    words = m.group("words").split()
    if m.group("action") == "press" and words:
        hold = float(words[1]) if len(words) > 1 else 0.5
        words[1:] = ["%g" % round(min(hold, max(PACE_HOLD, hold * pace)), 2)]
    at = "%s%g" % (m.group("at"), round(float(m.group("time")) * pace, 2))
    text = "%s %s" % (at.ljust(5), " ".join(((m.group("pad") or "") + " ".join([m.group("action")] + words)).split()))
    return (text.ljust(29) + " " + m.group("note") if m.group("note") else text) + "\n"


def pace_copy(path, pace, out_dir, reads=False):
    """A copy of the script in OUT_DIR, line for line, at PACE, its time
    limit at PACE too with PACE_ROOM more. With READS the runner makes the
    script's readings: one in a game ({game ...}) walks and fights as long as
    the game takes for it, whatever the pace, so such a path keeps its limit."""
    os.makedirs(out_dir, exist_ok=True)
    copy = os.path.join(out_dir, os.path.basename(path))
    with open(path) as f:
        lines = f.readlines()
    whole = reads and any(GAME_READING_RE.match(line) for line in lines)
    for i, line in enumerate(lines):
        if line.startswith("# menus:"):
            lines[i] = line if whole else re.sub(r"(--seconds[ =])([0-9.]+)", lambda m: "%s%d" % (
                m.group(1), round(float(m.group(2)) * pace + PACE_ROOM)), line)
        else:
            lines[i] = pace_line(line, pace)
    replace_text(copy, "".join(lines))
    return os.path.abspath(copy)


# --ready: a script's step comes at its time, whatever the game
# shows. On a machine so loaded that the game stands still for some seconds, a
# press then comes before its screen has opened, or before the row it is for
# has the focus, and the path goes wrong from there. With --ready the runner
# makes the steps itself, one by one, through the followed script: each at its
# time, and a press no earlier than when the screen and the row its comment
# names are up, and every press a tap, which the runtime holds until the game
# has read it once. The copies of one game share one clock, which stands still
# while a step waits, so the others' later steps wait with it and the steps of
# all copies keep the scripts' order.
# READY_SCREEN and READY_ROW: the named screen is on top, and the row has the
# focus, this many seconds before the press. READY_OPEN and READY_TURNS: the
# game has gone on this many times since that screen came, and since the last
# step (its tick count changed: once a frame at most, so one frame that takes
# seconds counts once), or not at all for READY_BLIND seconds (a screen where
# nothing runs) or READY_PAUSED seconds under CAMPAIGN_PAUSE, the campaign's
# pause screen, which stops the ticks. A dialog does not take a press while it
# opens.
# READY_FRAMES: the frames a level has presented before the first step in it (a
# level's first pictures are black). READY_SHOWN: the seconds after those
# frames, or after the newest picture stopped being black (a player who changed
# teams comes back over a black one), before the next step: port/play keeps a
# picture every 3 s, and the path is judged by the kept ones. READY_LEVEL: the
# longest wait for a level mark. READY_FAILS: a run ends at this many presses
# made without their screen or row, since nothing after them can go right.
# READY_END: a run ends this many seconds after the last step of its group, on
# the screen its path ends on, or READY_END_MOST seconds after it on whatever
# is there. READY_ROOM: the time limit has this many seconds more, since the
# runner ends the run. A film in front of the screens is no part of a path: no
# step is made while one plays, and where the game takes a button for its end
# the runner taps one (port/menus/films.py).
READY_LEAST, READY_MOST = 5.0, 600.0
READY_SCREEN, READY_ROW = 0.7, 0.15
READY_OPEN, READY_TURNS, READY_BLIND = 20, 10, 30.0
CAMPAIGN_PAUSE, READY_PAUSED = 0x12, 3.0
READY_FRAMES, READY_SHOWN = 60, 5.0
# A start in the game names no screen to wait for. In a first game the level
# mark holds it; in a second one the game's own countdown (10 s, whatever the
# pace) and the load come before it, so it waits until a level has begun since
# these screens were on top: the main menu, the title, the games list, a lobby,
# the post-game statistics and the sign-in. One of them may still be there for
# READY_GOES of the new level's ticks. A system link game opens behind the
# joining screen (0xe7: 1 to 23 s of it, and again for a copy the game brings
# back into the match), and takes no pause before it is gone; and a pause screen
# or dialog the step before closed is still there for a moment and takes the
# press for itself, another player's too. So it waits until no screen is left.
READY_MENUS, READY_GOES = (0x6, 0x9, 0xd, 0xe, 0x10, 0x1e), 30
READY_LEVEL = 300.0
READY_FAILS = 2
READY_END, READY_END_MOST = 12.0, 60.0
READY_ROOM = 900.0
# With --pictures each press also waits for a picture of its own screen, drawn
# READY_STILL seconds after the screen came and after the press before (screens
# and lists slide and fade in), and READY_KEPT more for the harness to keep it.
# (The first new picture seen then may have been drawn a while before, with the
# screen still on its way: it is the one after it that counts.)
READY_STILL, READY_KEPT = 1.2, 0.7
# The main menu opens on the choice made last, which the game keeps in its
# preferences: a run that begins on a kept cache's preferences finds the last
# run's. The scripts are written for a first start, so the runner brings the
# focus to the row the first step there names, with moves of its own.
MAIN_MENU = 0x6
# The games list puts its focus back on its first entry, a new game, when a
# game goes off it, which one does whose answers come two seconds apart
# (port/online/README.md, "The game's own limits"). The runner then moves it down again, as
# a person would, so many times at the most for a step.
GAMES_LIST, FINDS_MOST = 0xd, 20
PROGRAM_STOPS = "program stops"     # {program stops} in a step's comment: the program ends there, without a word
READY_COMMENT = "# made by port/menus/run.py when the game is ready for it: "


def ready_steps(play, path):
    """The steps of a script for --ready, in the file's order, and its
    problems: {line, text (as the runner adds it), level (a level mark), press,
    pad (from 0), button, screen (the id a press's comment names, or None),
    row ([row, rows] or None)}. The runner has a clock in seconds and the
    level's start; a time in the game's reads or ticks is a problem."""
    steps, _ = read_steps(play, path)
    offsets, mark = level_offsets(path)
    out, problems = [], []
    for s in steps:
        level = s["line"] == mark
        if not level and s["time"] is None and s["line"] not in offsets or s.get("clock") in ("reads", "ticks"):
            problems.append((s["line"], "--ready takes times in seconds and one level mark, not this one"))
            continue
        press = s["action"] in ("press", "tap")
        words = s["words"][:1] if press else s["words"]
        pad = s.get("pad", 1)
        screen = expected_screen(s["note"]) if press else None
        out.append({"line": s["line"], "level": level, "press": press, "pad": pad - 1,
                    "button": words[0] if press else None, "screen": screen if isinstance(screen, int) else None,
                    "row": expected_row(s["note"]) if press else None, "probe": measuring.probe_name(s["note"]),
                    "stops": measuring.probe_name(s["note"]) == PROGRAM_STOPS,
                    "text": "level mark" if level else " ".join(
                        ["+0"] + (["pad %d" % pad] if pad != 1 else []) + ["tap" if press else s["action"]] + words)})
    return out, problems


def ready_times(play, group, pace=1.0):
    """The second of each step of a group's scripts on one clock, one
    {line: second} for each path of GROUP: the first pads' own seconds up to a
    game's start, and from there the place slack_moments gives each copy's
    level, so a step made in one copy's level comes in the scripts' order
    with the other copies'. A copy's steps never go back in time. PACE is
    the factor for every one of them."""
    scripts = []
    for path in group:
        offsets, mark = level_offsets(path)
        scripts.append({"steps": read_steps(play, path)[0], "offsets": offsets, "mark": mark})
    _, clocks = slack_moments(scripts)
    zero = [s["time"] - clock[s["line"]] for x, (_, clock) in zip(scripts, clocks) for s in x["steps"]
            if s["time"] is not None and s["line"] in clock and s["line"] not in x["offsets"]]
    out = []
    for x, (level, clock) in zip(scripts, clocks):
        times, last = {}, 0.0
        start = None
        for s in x["steps"]:
            n = s["line"]
            if n == x["mark"]:
                at = start = zero[0] + level if zero else last
            elif n in x["offsets"]:
                at = (start if start is not None else last) + x["offsets"][n]
            else:
                at = s["time"] if s["time"] is not None else last
            last = max(last, at)
            times[n] = last * pace
        out.append(times)
    return out


def ready_copy(path, out_dir, write=True):
    """The script as port/play/run.py gets it with --ready: a copy in OUT_DIR,
    line for line, with every step as a comment, and its count of lines."""
    with open(path) as f:
        lines = f.read().splitlines()
    copy = os.path.abspath(os.path.join(out_dir, os.path.basename(path)))
    if write:
        os.makedirs(out_dir, exist_ok=True)
        with open(copy, "w") as f:
            f.write("".join("%s%s\n" % (READY_COMMENT if l.split("#", 1)[0].strip() else "", l) for l in lines))
    return copy, len(lines)


class ReadyClock:
    """The clock of the COPIES of one game: it starts when the last of them
    runs and stands still while any has a step that waits. It also knows which
    copies have made their last step, how many presses were made without their
    screen, and why the whole group ends early (FAILED), if it does."""

    def __init__(self, copies):
        self.copies = copies
        self.lock = threading.Lock()
        self.begun, self.held, self.done = set(), set(), set()
        self.start = self.since = self.last = self.failed = None
        self.lost, self.fails = 0.0, 0
        self.shared = {}        # (what the copies' measurements tell each other)

    def begin(self, who, now):
        with self.lock:
            self.begun.add(who)
            if len(self.begun) == self.copies and self.start is None:
                self.start = now

    def time(self, now):
        with self.lock:
            if self.start is None:
                return None
            return (self.since if self.held else now) - self.start - self.lost

    def hold(self, who, now):
        with self.lock:
            if not self.held:
                self.since = now
            self.held.add(who)

    def let_go(self, who, now):
        with self.lock:
            if who in self.held:
                self.held.discard(who)
                if not self.held:
                    self.lost += now - self.since

    def finish(self, who, now):
        with self.lock:
            self.done.add(who)
            self.last = now

    def gave_up(self):
        with self.lock:
            self.fails += 1
            if self.fails >= READY_FAILS and not self.failed:
                self.failed = "%d presses were made without the screen or row their steps name" % self.fails

    def fail(self, why):
        with self.lock:
            self.failed = self.failed or why

    def leave(self, who, now):
        """A copy whose run is over: the others do not wait for it."""
        self.let_go(who, now)
        if who not in self.done:
            self.fail("%s ended before its last step" % who)


class StepDriver:
    """Makes one copy's steps (ready_steps) at their TIMES on the group's
    CLOCK: poll() looks once and makes at most one step, by ADD, which gets
    the line for the end of the followed script (LINES long before the
    first). MOST: how long a press waits for its screen and row before it is
    made without them. ENDS: the screen the path ends on (path_faults). KEPT:
    the run begins on an earlier run's preferences, so the main menu may open
    on another row than the script's first step there names (MAIN_MENU)."""

    def __init__(self, who, steps, times, clock, lines, add, most, ends=None, pictures=False, kept=False):
        self.who, self.steps, self.times, self.clock = who, steps, times, clock
        self.count, self.add, self.most, self.ends = lines, add, most, ends
        self.next, self.lines, self.made, self.failed = 0, {}, [], []
        self.top = self.row = self.tick = None
        self.top_at = self.row_at = 0.0
        self.levels = self.levels_then = 0
        self.turns = self.turns_top = self.turns_then = 0
        self.made_at = self.hold_from = None
        self.levels_shown, self.frame_from, self.frames_at, self.dark_at = 0, 0, None, None
        self.marked = self.stands = False
        self.turns_level = self.turns_menus = None
        self.pictures, self.number, self.new_at, self.still_at = pictures, None, None, None
        self.kept, self.moves, self.finds = kept, [], []
        self.prober = None      # a settings.Probe: measures before a step that names a measurement
        self.film = self.stood = None       # (what films.read_film gave last; how long a step had waited as a film began)
        self.films = showing.Films(self.end_film)
        self.stopped = False    # (the step {program stops} was made)

    def see(self, now, top, row, tick):
        """The game's screen on top, its row with the focus and its tick."""
        if top != self.top:
            self.top, self.top_at, self.turns_top = top, now, self.turns
        if row != self.row:
            self.row, self.row_at = row, now
        if tick is not None:
            if self.tick is None or tick < self.tick:
                self.levels += 1        # the tick count gone back: a level began
                self.turns_level = self.turns
            self.turns += tick != self.tick
            self.stands = top == CAMPAIGN_PAUSE or self.stands and tick == self.tick
            self.tick = tick
        if top in READY_MENUS:
            self.turns_menus = self.turns

    def playing(self):
        """Whether the last level that began is a game's: no screen of the
        menus was on top in it, but for the moment the last one takes to go.
        (A copy back from a game is in the menus' own level.)"""
        return self.tick is None or self.turns_menus is None or \
            self.turns_menus - self.turns_level <= READY_GOES

    def ran(self, now, since, turns, most):
        """Whether the game has gone on MOST times since SINCE, when it had
        TURNS of them (yes in a program with no tick count to read). A
        campaign's pause stops the ticks: there its seconds count."""
        return self.tick is None or self.turns - turns >= most or now - since >= (
            READY_PAUSED if self.stands else READY_BLIND)

    def ready(self, step, now):
        if step["level"]:
            return self.levels != self.levels_then
        if self.made_at is not None and not self.ran(now, self.made_at, self.turns_then, READY_TURNS):
            return False
        if step["button"] == "start-button" and step["screen"] is None and (
                self.top is not None or now - self.top_at < READY_SCREEN or not self.playing()):
            return False
        if self.pictures and step["press"] and self.still_at is None or \
                self.still_at is not None and now - self.still_at < READY_KEPT:
            return False
        if step["screen"] is not None:
            if self.top != step["screen"] or now - self.top_at < READY_SCREEN or \
                    not self.ran(now, self.top_at, self.turns_top, READY_OPEN):
                return False
            if step["row"] is not None and (self.row is None or now - self.row_at < READY_ROW or any(
                    w is not None and w != g for w, g in zip(step["row"], self.row))):
                return False
        if not all(at is not None and now - at >= READY_SHOWN for at in [self.frames_at] + (
                [] if self.dark_at is None else [self.dark_at])):
            return False
        return not step.get("probe") or step.get("stops") or self.prober is None or \
            self.prober.done(step["probe"], step["pad"])

    def move(self, step, now, second):
        """Whether the main menu opened on another row than STEP, the
        script's first there, names, and a move towards that row was made: a
        tap of the first pad's, no step of the script's (its line is None)."""
        want = step["row"] or (None, None)
        if not self.kept or step["screen"] != MAIN_MENU or None in want or not self.row or None in self.row:
            return False
        row, rows = self.row
        if rows != want[1] or row == want[0] or len(self.moves) >= rows or now - self.row_at < READY_ROW or \
                not self.ready(dict(step, row=None), now):
            return False
        button = "dpad-up" if (row - want[0]) % rows <= (want[0] - row) % rows else "dpad-down"
        self.moves.append([round(second, 2), button, row, want[0], rows, step["line"]])
        self.put({"text": "+0 tap " + button, "line": None})
        self.made_at, self.turns_then = now, self.turns
        return True

    def find_again(self, step, now, second):
        """Whether STEP waits for a game on the games list whose focus is
        back on a row above it, and a tap down was made: no step of the
        script's (its line is None)."""
        want = (step["row"] or (None,))[0]
        if step["screen"] != GAMES_LIST or want is None or not self.row or None in self.row:
            return False
        row, rows = self.row
        if row >= want or rows < want or len(self.finds) >= FINDS_MOST or now - self.row_at < READY_ROW or \
                not self.ready(dict(step, row=None, probe=None), now):
            return False
        self.finds.append([round(second, 2), step["line"]])
        self.put({"text": "+0 tap dpad-down", "line": None})
        self.made_at, self.turns_then = now, self.turns
        return True

    def pass_film(self, now, second):
        """While a film plays every wait stands still, and a button ends the
        film as soon as the game takes one for it. A step's own wait goes on
        after it from where it stood: the game plays a film whenever nobody
        presses for a while, and a step whose screen never comes would else
        never be given up."""
        played = self.films.plays()
        if not self.films.look(self.film, second):
            if played:
                self.hold_from = None if self.stood is None else now - self.stood
                if self.hold_from is None:
                    self.clock.let_go(self.who, now)
            return False
        if not played:
            self.stood = None if self.hold_from is None else now - self.hold_from
        if self.hold_from is None:
            self.clock.hold(self.who, now)
        self.hold_from = now
        return True

    def end_film(self):
        """The tap that ends a film, but for one that a measurement watches."""
        if self.prober is None or not (self.prober.active and self.prober.name.startswith("film ")):
            self.put({"text": "+0 tap " + showing.BUTTON, "line": None})

    def put(self, step):
        self.add(step["text"] + "\n")
        self.count += 1
        self.lines[self.count] = step["line"]

    def shown(self, now, picture):
        """The newest picture: (its frame's number, whether it is black), or
        None for a run without one."""
        number, black = picture or (None, False)
        if self.levels != self.levels_shown:
            self.levels_shown, self.frame_from, self.frames_at = self.levels, number or 0, None
        if self.frames_at is None and (number is None or number - self.frame_from >= READY_FRAMES):
            self.frames_at = now if number is not None else now - READY_SHOWN
        if black:
            self.dark_at = now
        if self.pictures:
            came = max(self.top_at, self.made_at or 0.0)
            if self.still_at is not None and self.still_at < came:
                self.still_at = None
            if number != self.number:
                self.number = number
                if self.still_at is None and now - came >= READY_STILL:
                    if self.new_at is not None and self.new_at >= came:
                        self.still_at = now
                    self.new_at = now

    def poll(self, now, second, picture=None):
        """One look at NOW (SECOND of the run), PICTURE as for shown."""
        self.shown(now, picture)
        if self.pass_film(now, second):
            return
        at = self.clock.time(now)
        if self.next >= len(self.steps) or at is None or at < self.times[self.steps[self.next]["line"]]:
            return
        step = self.steps[self.next]
        if not self.ready(step, now):
            if self.hold_from is None:
                self.hold_from = now
                self.clock.hold(self.who, now)
            if self.move(step, now, second) or self.find_again(step, now, second) or now - self.hold_from < (
                    READY_LEVEL if step["level"] else self.most + (measuring.WALK_MOST if step.get("probe") else 0)):
                return
            self.failed.append(step["line"])
            if step["level"]:
                self.clock.fail("no level began within %g s of the step before the level mark" % READY_LEVEL)
                return
            self.clock.gave_up()
        waited = 0.0
        if self.hold_from is not None:
            waited, self.hold_from = now - self.hold_from, None
            self.clock.let_go(self.who, now)
        self.made.append([step["line"], round(second, 2), round(waited, 2)])
        if step.get("probe") and self.prober is not None:
            self.prober.leave(step["probe"])
        if step.get("stops"):
            self.stopped = True         # (the runner ends the program in the middle of what it does)
        elif not step["level"]:
            self.put(step)
        if step["screen"] == MAIN_MENU:
            self.kept = False       # from here on the menu's rows are the script's own
        self.next += 1
        self.made_at, self.turns_then, self.levels_then = now, self.turns, self.levels
        if self.next == len(self.steps):
            self.clock.finish(self.who, now)
        elif self.steps[self.next]["level"] and not self.marked:
            # the runtime counts the levels that begin after the line before
            # its mark, so it gets the mark with that line
            self.marked = True
            self.put(self.steps[self.next])

    def over(self, now):
        """Why the run may end now, or None: its group failed, or every copy
        has made its last step and this one is where its path ends."""
        if self.stopped:
            return "the program was stopped, as its script asks"
        if self.clock.failed:
            return self.clock.failed
        if len(self.clock.done) < self.clock.copies:
            return None
        since = now - self.clock.last
        there = self.ends == "any" or (self.top == self.ends and now - self.top_at >= READY_END / 4)
        if since >= READY_END_MOST or since >= READY_END and there:
            return "%.0f s after the last step" % since
        return None


def ready_words(ready):
    """The table's line on --ready's waits."""
    made = ready["made"]
    late = [m for m in made if m[2] >= 0.05]
    text = "steps made by the runner, each once its screen and row were up (--ready): %d, of which %d waited, %.1f s " \
           "in all" % (len(made), len(late), sum(m[2] for m in late))
    if late:
        longest = max(late, key=lambda m: m[2])
        text += ", the longest %.1f s (line %d)" % (longest[2], longest[0])
    if ready["failed"]:
        text += "; made without them after %g s: line%s %s" % (
            ready["most"], "" if len(ready["failed"]) == 1 else "s", ", ".join(str(n) for n in ready["failed"]))
    moves = ready.get("moves")
    if moves:
        text += "; the main menu opened on row %d of %d, the choice made last in the kept preferences: %d move%s of " \
                "the runner's own brought the focus to row %d for line %d" % (
                    moves[0][2], moves[0][4], len(moves), "" if len(moves) == 1 else "s", moves[0][3], moves[0][5])
    finds = ready.get("finds")
    if finds:
        text += "; the games list lost its focus to its first entry: %d move%s of the runner's own brought it back for " \
                "line %s" % (len(finds), "" if len(finds) == 1 else "s", ", ".join(sorted(set(str(f[1]) for f in finds))))
    if ready.get("films"):
        text += "; films in front of the screens, which no step's wait counts: %s" % ", ".join(
            "from %.1f s to %s" % (a, "the end" if b is None else "%.1f s" % b) for a, b in ready["films"])
    return text


def parent_of(pid):
    """The process PID was started by, or None."""
    try:
        with open("/proc/%d/stat" % pid) as f:
            stat = f.read()
        return int(stat[stat.rindex(")") + 2:].split()[1])
    except (OSError, ValueError, IndexError):
        return None


def end_game(game):
    """Ends the run of GAME before its time limit, with its whole report:
    link.py, which started it, takes an interrupt as it takes the time limit.
    Another program that started the game (a test's)
    gets nothing: the game itself is asked to end."""
    parent = parent_of(game)
    try:
        with open("/proc/%d/cmdline" % parent, "rb") as f:
            link = any(os.path.basename(w) == b"link.py" for w in f.read().split(b"\0"))
        os.kill(parent if link else game, signal.SIGINT if link else signal.SIGTERM)
    except (OSError, TypeError):
        pass


# port/play/run.py started with the interrupt's default action, whatever the
# runner itself was started with (a shell's background jobs ignore it, and so
# would link.py: end_game)
TAKES_INTERRUPT = "import os, signal, sys; signal.signal(signal.SIGINT, signal.SIG_DFL); " \
                  "os.execv(sys.argv[1], sys.argv[1:])"


def frames_presented(path):
    """port/play's progress.tsv (link.py reads it every 0.1 s): [(second,
    frames presented)]."""
    rows = []
    if not path or not os.path.exists(path):
        return rows
    with open(path, errors="replace") as f:
        lines = f.read().splitlines()
    for line in lines[1:]:
        parts = line.split("\t")
        try:
            rows.append((float(parts[0]), int(parts[1])))
        except (ValueError, IndexError):
            continue
    return rows


def frame_at(rows, second):
    """The frames presented by SECOND (None before the first row)."""
    found = None
    for s, n in rows:
        if s <= second:
            found = n
        else:
            break
    return found


def frame_intervals(rows, after=0.0, stops=()):
    """The seconds between frames presented, from AFTER on (a frame counts
    from the 0.1 s row it first shows in), less the time the gate held the
    game stopped within a gap (STOPS: [start, end] in run seconds)."""
    times, prev = [], None
    for s, n in rows:
        if prev is not None and n > prev and s >= after:
            times += [s] * (n - prev)
        prev = n
    gaps = []
    for a, b in zip(times, times[1:]):
        held = sum(max(0.0, min(b, e) - max(a, s)) for s, e in stops)
        if b - a - held > 0:
            gaps.append(b - a - held)
    return gaps


def gate_stops(reads, holds=None):
    """The gate's stops of the game, [start, end] in run seconds: each
    read's own record or, in a table from before it was kept, the read
    second plus the script's hold (HOLDS, 8 s without) and the margin."""
    out = []
    for r in reads or []:
        if r.get("stops"):
            out += [tuple(x) for x in r["stops"]]
        elif r.get("paused"):
            end = r["second"] + (holds or {}).get(r.get("button"), 8.0) + GATE_MARGIN
            out.append((end - r["paused"], end))
    return out


def measured_frame_time(paths, after=100.0, stops=None):
    """The menus' frame time over the progress tables PATHS (from AFTER s
    of each run on, past the title and the profile screens; STOPS: {path:
    the gate's stops in that run}, which do not count): median, the
    slowest tenth's floor and the slowest, or None with too few frames."""
    gaps = []
    for p in paths:
        gaps += frame_intervals(frames_presented(p), after, (stops or {}).get(p, ()))
    if len(gaps) < 10:
        return None
    gaps.sort()
    return {"frames": len(gaps) + 1, "median": gaps[len(gaps) // 2], "p90": gaps[int(len(gaps) * 0.9)],
            "slowest": gaps[-1]}


def auto_dpad_hold(measured, gate):
    """The d-pad hold scaled from a measured frame time: with the gate, a
    second longer than the slowest frame (the game must read the press at
    least once; the gate stops the repeat), at least GATED_DPAD_HOLD and 8
    s at most; without it, one and a half median frames (a hold moves once
    while a frame takes half the hold to the hold), 0.5 to 6 s."""
    if gate:
        if not measured:
            return 8.0
        return round(min(8.0, max(GATED_DPAD_HOLD, measured["slowest"] + 1.0)), 1)
    if not measured:
        return 1.5
    return round(min(6.0, max(0.5, 1.5 * measured["median"])), 1)


def script_paths(names):
    if not names:
        return sorted(glob.glob(os.path.join(SCRIPTS, "*.txt")))
    out = []
    for n in names:
        for cand in (n, os.path.join(SCRIPTS, n), os.path.join(SCRIPTS, n + ".txt")):
            if os.path.isfile(cand):
                out.append(os.path.abspath(cand))
                break
        else:
            raise SystemExit("menus/run.py: no script %r in port/menus/scripts" % n)
    return out


# ---------------------------------------------------------------- screens

# the screen bases: each takes the screen id first; a class whose own
# constructor takes `long screen_id` first and passes it on first to a
# screen base is one too (the profile settings screens' c_profile_setting_screen)
SCREEN_BASES = ("c_ui_screen", "c_screen_with_menu", "c_dialog_screen")
SCREEN_CTOR_RE = re.compile(r"\b(\w+)::\1\s*\(([^)]*)\)\s*:\s*(\w+)\s*\(\s*([^,()]+(?:\([^()]*\))?)\s*,", re.S)
# a load procedure that passes a number to the constructor after the
# parameters: the id only when that constructor's fourth parameter is the
# screen id (the maps and game types screens'; the playlist and emblem
# screens take a mode there)
SCREEN_NEW_RE = re.compile(r"new\s+(\w+)\s*\(\s*parameters->channel\s*,\s*parameters->window_slot\s*,\s*parameters->user_flags\s*,"
                           r"\s*(0x[0-9a-fA-F]+|\d+)\s*[,)]")
# a load procedure that passes the id first (the custom game profile
# screen's: new c_custom_game_profile_screen(0xf, parameters->channel, ...))
SCREEN_NEW_FIRST_RE = re.compile(r"new\s+(\w+)\s*\(\s*(0x[0-9a-fA-F]+|\d+)\s*,\s*parameters->channel\s*,"
                                 r"\s*parameters->window_slot\s*,")
# a load procedure that sets the id after the constructor (the variant
# category options screen's: new c_variant_category_options_screen(...), then
# screen->screen_id = 0xde), in the same procedure
SCREEN_SET_RE = re.compile(r"\b(\w+)\s*\*\s*screen\s*=\s*new\s+\1\s*\([^;]*;(?:(?!\n\}).)*?"
                           r"screen->screen_id\s*=\s*(0x[0-9a-fA-F]+|\d+)\s*;", re.S)
# a constructor that gives its screen another id for another window
SCREEN_OWN_RE = re.compile(r"\n(\w+)::\1\([^{;]*\{(?:(?!\n\}).)*?\n\t+set_screen_id\((0x[0-9a-fA-F]+)\);", re.S)
# a constructor that passes the base an inline function of its mode (the
# emblem screens': emblem_screen_id(mode)); that function's cases give the
# ids, read from its body (`screen_id = 0x31;` ...)
SCREEN_ID_FUNC_RE = r"\b(?:long|int)\s+%s\s*\([^)]*\)\s*\{(.*?)\n\}"
SCREEN_ID_SET_RE = re.compile(r"\bscreen_id\s*=\s*(0x[0-9a-fA-F]+|\d+)\s*;")
NUMBER_RE = re.compile(r"^(0x[0-9a-fA-F]+|\d+)$")


def screen_names(src=SRC):
    """Screen id -> the game source's class names for it: each screen's
    constructor passes its id to a screen base (or an inline function of
    its mode that gives it), or its load procedure passes the id to the
    constructor (after the parameters where the constructor takes the
    screen id there, or first), or sets it on the screen it made."""
    texts = []
    for path in sorted(glob.glob(os.path.join(src, "*.cpp"))):
        with open(path, errors="replace") as f:
            texts.append(f.read())
    ctors = []
    for text in texts:
        for m in SCREEN_CTOR_RE.finditer(text):
            params = [p.strip() for p in m.group(2).split(",")]
            ctors.append((m.group(1), params, m.group(3), m.group(4).strip(), text))
    bases = set(SCREEN_BASES)
    grew = True
    while grew:
        grew = False
        for cls, params, base, first, _ in ctors:
            if (cls not in bases and base in bases and params and params[0].split()[-1:] == ["screen_id"]
                    and first == "screen_id"):
                bases.add(cls)
                grew = True
    id_fourth = set(cls for cls, params, _, _, _ in ctors
                    if len(params) > 3 and params[3].split()[-1:] == ["screen_id"])
    names = {}

    def add(sid, cls):
        names.setdefault(int(sid, 0), set()).add(cls)
    for cls, params, base, first, text in ctors:
        if base not in bases:
            continue
        if NUMBER_RE.match(first):
            add(first, cls)
            continue
        call = re.match(r"^(\w+)\s*\(", first)
        if call:
            for body in [m.group(1) for t in texts
                         for m in re.finditer(SCREEN_ID_FUNC_RE % re.escape(call.group(1)), t, re.S)][:1]:
                for sid in SCREEN_ID_SET_RE.findall(body):
                    add(sid, cls)
    # the plain words first: most files have none, and the patterns are slow
    # over the whole source
    for text in texts:
        if "parameters->channel" in text:
            for m in SCREEN_NEW_RE.finditer(text):
                if m.group(1) in id_fourth:
                    add(m.group(2), m.group(1))
            for m in SCREEN_NEW_FIRST_RE.finditer(text):
                add(m.group(2), m.group(1))
        if "screen->screen_id" in text:
            for m in SCREEN_SET_RE.finditer(text):
                add(m.group(2), m.group(1))
        # a constructor that gives itself another id in another window (the
        # pause screen's stick and button layouts)
        if "\tset_screen_id(0x" in text:
            for m in SCREEN_OWN_RE.finditer(text):
                add(m.group(2), m.group(1))
    return dict((k, "/".join(sorted(v))) for k, v in names.items())


def watch_specs():
    """link.py --watch specs: each window's screen id, then the two dialog
    windows' dialog id."""
    specs = ["%s+0x%x->0x%x" % (MANAGER, off, SCREEN_ID) for _, off in WINDOWS]
    specs += ["%s+0x%x->0x%x" % (MANAGER, off, DIALOG_ID) for _, off in DIALOG_WINDOWS]
    return specs


def read_watch(path):
    """watch.tsv: [(seconds, {window: screen id}, {window: dialog id})]."""
    rows = []
    if not os.path.exists(path):
        return rows
    with open(path, errors="replace") as f:
        lines = f.read().splitlines()
    if not lines:
        return rows
    head = lines[0].split("\t")
    specs = watch_specs()
    col = dict((spec, head.index(spec)) for spec in specs if spec in head)
    for line in lines[1:]:
        parts = line.split("\t")
        try:
            seconds = float(parts[0])
        except (ValueError, IndexError):
            continue

        def value(spec):
            i = col.get(spec)
            if i is None or i >= len(parts) or not parts[i]:
                return None
            return int(parts[i], 16)
        screens = {}
        for (window, off) in WINDOWS:
            v = value("%s+0x%x->0x%x" % (MANAGER, off, SCREEN_ID))
            if v is not None:
                screens[window] = v
        dialogs = {}
        for (window, off) in DIALOG_WINDOWS:
            v = value("%s+0x%x->0x%x" % (MANAGER, off, DIALOG_ID))
            if v is not None and screens.get(window) in DIALOG_SCREENS:
                dialogs[window] = v
        rows.append((seconds, screens, dialogs))
    return rows


def describe(screens, dialogs, names):
    """A watch row in words: each window's screen from the top down."""
    parts = []
    for window, _ in WINDOWS:
        if window in screens:
            sid = screens[window]
            text = "%s %s (0x%x)" % (window, names.get(sid, "screen"), sid)
            if window in dialogs:
                text += " %s 0x%x" % (SCREEN_DETAILS[sid][1] if sid in SCREEN_DETAILS else "dialog",
                                      dialogs[window])
            parts.append(text)
    return "; ".join(parts) or "no screen"


def top_screen(screens):
    for window, _ in WINDOWS:
        if window in screens:
            return screens[window]
    return None


def state_at(watch, second):
    """The newest watch row at or before SECOND (None before the first)."""
    found = None
    for row in watch:
        if row[0] <= second:
            found = row
        else:
            break
    return found


# ---------------------------------------------------------------- tables

def claim_reads(pad, reads):
    """Each press's read: the first read of its button on its gamepad the
    game made at or after the press came and before the next press of the
    same button there. The two clocks are not quite one, so a read may seem to
    come a while before its press: half a second, but no more than a quarter
    of the time between two presses of the button (0.7 s at a short pace, where
    half a second would take one press's read for the next one's)."""
    claimed, out, starts, last = set(), [], [], {}
    for p in pad:
        at, key = p.get("run second"), (press_button(p), p.get("pad", 0))
        if at is None:
            starts.append(None)
            continue
        starts.append(at - min(0.5, max(0.0, at - last.get(key, -1e9)) / 4))
        last[key] = at
    for i, p in enumerate(pad):
        button, gamepad = press_button(p), p.get("pad", 0)
        at = p.get("run second")
        nxt = next((start for q, start in zip(pad[i + 1:], starts[i + 1:]) if press_button(q) == button
                    and q.get("pad", 0) == gamepad and start is not None), None)
        found = None
        if at is not None:
            for j, r in enumerate(reads):
                if (j in claimed or r["button"] != button or r.get("gamepad", 0) != gamepad
                        or r["second"] < starts[i]):
                    continue
                if nxt is not None and r["second"] >= nxt:
                    break
                found = j
                break
        if found is not None:
            claimed.add(found)
        out.append(reads[found] if found is not None else None)
    return out


TAP_WHAT_RE = re.compile(r"^(\S+) tap\b")


def split_pad(what):
    """A runtime step's text without its pad prefix ('pad 2: a-button
    down'), and the gamepad's index (0 to 3, as the game's input states
    count them): the first's when there is no prefix."""
    m = PAD_PREFIX_RE.match(what or "")
    if m:
        return int(m.group("n")) - 1, m.group("what")
    return 0, what or ""


def report_pad(p):
    """A run report's gamepad step: its gamepad's index (0 to 3) and its
    text without the pad. The runtime's 'pad N: ' prefix stays in the text
    of a line the runner appended; a port/play reader that knows the pad word
    gives the step a 'pad' of its own (1 to 4) and takes the prefix off. A
    step taken for the first pad's would claim the first pad's reads."""
    pad, bare = split_pad(p.get("what", ""))
    n = p.get("pad")
    if not pad and isinstance(n, int) and not isinstance(n, bool) and 1 <= n <= PADS:
        pad = n - 1
    return pad, bare


def press_button(p):
    """A press's button (its step's text without the pad prefix)."""
    if p.get("button"):
        return p["button"]
    return (report_pad(p)[1].split() or [""])[0]


def pad_presses(report, line_map=None):
    """The run report's gamepad steps that put a button down (a press's
    down, a tap), each with its script line, its gamepad (0 to 3) and its
    button: an appended line's number in the followed copy is LINE_MAP's
    ({copy line: script line}, or None for a move of the runner's own); a
    tap's step reads 'BUTTON tap', a step of
    another pad 'pad N: BUTTON ...' (or its own 'pad', report_pad), which
    the table's step names either way."""
    line_map = dict((int(k), v) for k, v in (line_map or {}).items())
    out = []
    for p in report.get("summary", {}).get("gamepad", []):
        if "line" not in p:
            continue
        pad, bare = report_pad(p)
        prefix = "pad %d: " % (pad + 1) if pad else ""
        m = TAP_WHAT_RE.match(bare)
        if m:
            p = dict(p, what="%s%s tap" % (prefix, m.group(1)))
        elif not bare.endswith(" down"):
            continue
        else:
            p = dict(p, what=prefix + bare)
        p = dict(p, pad=pad, button=(bare.split() or [""])[0])
        if p["line"] in line_map:
            p = dict(p, line=line_map[p["line"]])
        out.append(p)
    return out


TAP_UP_RE = re.compile(r"^(\S+) up \(read by the game\)$")


def tap_releases(report, line_map=None):
    """{(script line, button): [run seconds]} of the runtime's releases of
    taps ('BUTTON up (read by the game)', 'pad N: ...' for another pad;
    made once the game's read has seen the tap down): the evidence that the
    game read a tap the runner's poll did not see counted (a count of 1
    lasts one frame; two reads under 10 ms apart end it before the next
    poll)."""
    line_map = dict((int(k), v) for k, v in (line_map or {}).items())
    out = {}
    for p in report.get("summary", {}).get("gamepad", []):
        m = TAP_UP_RE.match(report_pad(p)[1])
        if m and "line" in p and p.get("run second") is not None:
            out.setdefault((line_map.get(p["line"], p["line"]), m.group(1)), []).append(p["run second"])
    return out


def row_words(row, rows):
    """A focus reading (or an expected one) in words."""
    def word(v):
        return "?" if v is None else str(v)
    return "no row" if row == 0 and rows is None else "row %s of %s" % (word(row), word(rows))


# the presses of a run that set its clock (own_times)
OWN_LEAST = 3


def own_times(report, rows, made):
    """The report's presses at the runtime's own seconds, set to the runner's
    clock by the steps the runner made itself (MADE, {line: second}): a harness
    notes a press when it reads the runtime's line, up to four tenths of a
    second late and each time by another delay, while a move can have changed
    the row by then. The runtime has a step no earlier than the runner makes it,
    and some of them at once, so the two clocks are apart by the longest time
    from the one to the other. (The game's reads cannot say it: how long they
    come after the press is what the times are taken for.) Returns whether there
    were enough of them."""
    apart = [made[r["line"]] - r["script second"] for r in rows
             if r["line"] in made and r.get("script second") is not None]
    if len(apart) < OWN_LEAST:
        return False
    for p in report.get("summary", {}).get("gamepad") or []:
        if "line" in p and p.get("script second") is not None:
            p["run second"] = round(p["script second"] + max(apart), 3)
    return True


def press_rows(report, watch, names, steps, reads=(), progress=(), saves=(), line_map=None, known=None, focus=(),
               made=None, moves=None):
    """One row per press: what was on top when it came, when the game read
    it (the second, the frame, the screen on top then, the most frames the
    game counted it down, the moves a d-pad press made, the seconds the gate
    held the game) and before the next press, whether the screen the game
    read it on is the one the script names, and the newest kept frame
    before the next press (numbers only); with SAVES, the save folders
    counted then. KNOWN says that the runner read the button counts (by
    default when it saw any press read): a press it did not see read is
    then "not read", whatever was on top. FOCUS is the readings of the row
    that has the focus (read_focus, with their seconds): a press whose
    comment names a row is held to it, by the same reading in time as the
    screen. MADE: the seconds at which the runner made steps of its own
    accord (--ready), {script line: second}, and MOVES the ones it made of
    its own to bring the focus to a step's row, [second, button, ...]."""
    known = bool(reads) if known is None else known
    made = made or {}
    notes = dict((s["line"], s["note"]) for s in steps)
    pad = pad_presses(report, line_map)
    if not pad and not report.get("frames"):
        # no run report (the guard stopped the run, or the run left none):
        # the script's own times, which count from the game's input
        # start-up, a tenth of a second or so after the game's start
        last = watch[-1][0] if watch else 0.0
        if reads:
            last = max(last, max(r["second"] for r in reads))
        # (or, where the runner made the steps, the seconds at which it did, and the moves of its own among them)
        at = made or dict((s["line"], s["time"]) for s in steps if s["time"] is not None and s["time"] <= last)
        pad = [{"line": s["line"], "run second": at[s["line"]], "what": "%s%s %s (%s time)" % (
                    "pad %d: " % s["pad"] if s.get("pad", 1) != 1 else "", s["words"][0],
                    "tap" if s["action"] == "tap" else "down", "runner's" if made else "script"), "note": s["note"], "pad": s.get("pad", 1) - 1,
                "button": s["words"][0]} for s in steps
               if s["action"] in ("press", "tap") and s["words"] and s["line"] in at]
        pad = sorted(pad + [{"line": None, "run second": m[0], "what": "%s tap" % m[1], "button": m[1], "pad": 0} for m in moves or ()],
                     key=lambda p: p["run second"])
    frames = sorted(report.get("frames", []), key=lambda f: f["second"])
    reached = report.get("summary", {}).get("reached", {})
    # with no report, the run was read until the newest of the runner's own
    # readings (screens, reads and their releases, save counts)
    end = reached.get("seconds") or max([watch[-1][0] if watch else 0.0] + [at for at, _ in saves or ()] +
                                        [r.get("up") or r["second"] for r in reads])
    got = claim_reads(pad, list(reads))
    released = tap_releases(report, line_map)
    rows = []
    for i, p in enumerate(pad):
        if p["line"] is None:
            continue            # the runner's own (StepDriver.move): it has its read, and no line to judge
        at = p.get("run second")
        button = press_button(p)
        nxt = next((q.get("run second") for q in pad[i + 1:] if q.get("run second") is not None), None)
        until = nxt if nxt is not None else end
        before = state_at(watch, at) if at is not None else None
        after = state_at(watch, until - 0.01) if until is not None else None
        expect = expected_screen(notes.get(p["line"], p.get("note", "")))
        read = got[i]
        if read is None and p["what"].endswith(" tap") and at is not None:
            # the runner's poll missed the one frame's count: the runtime's
            # release says the game read it, within a frame of the tap
            up = next((t for t in released.get((p["line"], button), []) if t >= at - 0.5), None)
            if up is not None:
                # (held to the reading before the tap, as every other read is.
                # The tap's own second is known to half a second at worst, and
                # the row it led to can be read before it; but no tap comes
                # before the runner made it)
                prior = max(made[p["line"]], at - 0.5) if p["line"] in made else at
                read = {"second": up, "most": 1, "top": None, "before": min(prior, at - 0.015), "up": up,
                        "by": "runtime"}
        top = top_screen(before[1]) if before else None
        # the screen the press acted on: the last reading before the game's
        # read, that is no later than the count poll before the one that saw
        # it (a reading in the same tick, taken just before the counts, can
        # already show the screen the press opened in the same frame; tables
        # from before "before" was kept: 15 ms before the read)
        read_on = None
        if read:
            prior = state_at(watch, read.get("before", read["second"] - 0.015))
            read_on = top_screen(prior[1]) if prior else read.get("top")
        on = read_on if read_on is not None else top
        if known and read is None:
            verdict = "not read"
        elif expect is None or expect == "any":
            verdict = "-"
        elif on is None:
            verdict = "no screen read"
        else:
            verdict = "yes" if on == expect else "no"
        moment = read.get("before", read["second"] - 0.015) if read else at
        held = state_at(focus, moment) if moment is not None else None
        # (a reading of the row says which screen it was on: one from before
        # the screen on top opened says nothing about it)
        on_row = list(held[3:5]) if held and on is not None and held[2] == on else None
        want = expected_row(notes.get(p["line"], p.get("note", "")))
        if want is None or verdict == "not read":
            on_the_row = "-"
        elif on_row is None:
            on_the_row = "no row read"
        else:
            on_the_row = "yes" if all(w is None or w == g for w, g in zip(want, on_row)) else "no"
        frame = None
        if at is not None:
            for fr in frames:
                if fr["second"] < until:
                    frame = fr
        row = {"line": p["line"], "script second": p.get("script second"), "run second": at,
               "step": p["what"], "pad": p.get("pad", 0) + 1, "note": notes.get(p["line"], p.get("note", "")),
               "expected": expect, "screen before": describe(before[1], before[2], names)
               if before else "not read yet", "top before": top, "as expected": verdict,
               "screen after": describe(after[1], after[2], names) if after else "not read yet",
               "top after": top_screen(after[1]) if after else None,
               "saves after": saves_at(saves, until - (0.01 if nxt is not None else 0.0))
               if saves and until is not None else None,
               "frame": None if frame is None else dict((k, frame[k]) for k in (
                   "number", "second", "lit", "pixels", "colours", "crc") if k in frame),
               "read": None, "expected row": want, "row": on_row, "row as expected": on_the_row}
        if read:
            row["read"] = {"second": read["second"], "frame": frame_at(progress, read["second"]),
                           "on": read_on, "top": read.get("top"), "most": read["most"],
                           "moves": dpad_moves(read["most"]) if button in DPAD else 1,
                           "paused": read.get("paused", 0.0), "up": read.get("up")}
            if read.get("by"):
                row["read"]["by"] = read["by"]
        rows.append(row)
    return rows


def answers(rows, focus, watch, pictures):
    """Puts into each press's row what the game answered it with:
    [the second the game read it, the second the screens or the row in focus
    were seen changed, the second the first picture made after that was there],
    all from PICTURES, [(second, number)] of every picture the runner saw. A
    press that changed nothing before the next one has none."""
    turns = sorted([f[0] for f in focus] + [w[0] for w in watch])
    reads = [r["read"]["second"] if r.get("read") else None for r in rows]
    for i, r in enumerate(rows):
        r["answer"] = None
        if reads[i] is None:
            continue
        until = next((x for x in reads[i + 1:] if x is not None), float("inf"))
        since = r["read"].get("before", reads[i] - 0.015)
        turn = next((t for t in turns if since < t < until), None)
        if turn is not None:
            shown = [p for p in pictures if p[0] > turn]
            # (the picture the change was seen beside was begun before it: the next number is the first made after)
            newest = max([p[1] for p in pictures if p[0] <= turn] or [0])
            first = next((p for p in shown if p[1] > newest + 1), None)
            if first is not None:
                r["answer"] = [round(reads[i], 3), round(turn, 3), round(first[0], 3)]


def answer_lines(rows):
    """The presses' times to their pictures in words, the slowest first."""
    timed = sorted(((r["answer"][2] - r["run second"], r) for r in rows if r.get("answer") and r.get("run second")),
                   key=lambda x: -x[0])
    if not timed:
        return []
    out = ["press to picture: %d presses, median %.2f s, longest %.2f s" % (
        len(timed), timed[len(timed) // 2][0], timed[0][0])]
    for whole, r in timed[:5]:
        read, turn, picture = r["answer"]
        out.append("  %.2f s: %.2f to the game's read, %.2f to the change, %.2f to its picture; line %s, %s" % (
            whole, read - r["run second"], turn - read, picture - turn, r["line"], r["note"]))
    return out


def own_pictures(rows):
    """[the presses with a picture taken after the game read them and before
    the next press, the presses with any picture]: a press whose next one
    comes sooner than a picture is kept (an A right after a d-pad tap) has
    only the picture before it, and its own screen is not seen."""
    seen = [r for r in rows if r.get("frame") and (r.get("read") or r["run second"] is not None)]
    return [sum(r["frame"]["second"] >= (r["read"]["second"] if r.get("read") else r["run second"]) for r in seen),
            len(seen)]


def screens_in_order(watch, names):
    """The run's screens in the order they came: each change of the
    windows' screens, with its second."""
    out, prev = [], None
    for seconds, screens, dialogs in watch:
        text = describe(screens, dialogs, names)
        if text != prev:
            out.append({"second": seconds, "screens": text, "top": top_screen(screens)})
            prev = text
    return out


# how a run that played its script to the end stops
STILL_GOING = "still going at the time limit"
STILL_ENDED = "still going when the runner ended it"


def stop_words(report):
    s = report.get("summary", {}).get("stop", {})
    if (s.get("ended") or {}).get("kind") == "interrupt":
        return STILL_ENDED
    if s.get("time limit"):
        return STILL_GOING + " (main thread: %s)" % s.get("main thread", "?")
    if "signal" in s:
        chain = " <- ".join(p.get("text", "") for p in s.get("chain", [])[:6])
        return "signal %s at %s: %s%s" % (s["signal"], s.get("at", {}).get("text", "?"), s.get("what", ""),
                                          (" (chain: %s)" % chain) if chain else "")
    if "missing" in s:
        return "a missing function, %s (%s), called from %s" % (s["missing"], s.get("group", ""),
                                                                s.get("called from", {}).get("text", "?"))
    return s.get("text", "no stop recorded")


def read_words(read, names):
    if not read:
        return "not read by the game"
    text = "read at %.1f s" % read["second"]
    if read.get("by") == "runtime":
        text = ("read by %.1f s (the runtime's release of the tap; the runner's poll missed its one frame's "
                "count)" % read["second"])
    if read.get("frame") is not None:
        text += " (frame %d)" % read["frame"]
    if read.get("on") is not None:
        text += " on %s (0x%x)" % (names.get(read["on"], "screen"), read["on"])
    if read.get("top") is not None and read["top"] != read.get("on"):
        text += ", then %s (0x%x) on top" % (names.get(read["top"], "screen"), read["top"])
    text += ", counted down %d frame%s" % (read["most"], "" if read["most"] == 1 else "s")
    if read.get("moves") is not None and read["moves"] != 1:
        text += ", MOVED %d TIMES" % read["moves"]
    if read.get("paused"):
        text += ", the gate held the game %.1f s" % read["paused"]
    return text


def every_frame_lines(every, most=60):
    """The table's lines for the frames read with --every-frame (none
    without them)."""
    if not every:
        return []
    p = every["parity"]
    lines = ["every frame (the frame file written on the presenting thread for each frame): %d frames read, "
             "numbers %d to %d, %d numbers between them not read" % (every["read"], every["first"], every["last"],
                                                                    every["missed"]),
             "  from %g s on, with the 3D backdrop (over %d pixels lit) / without / near black (under %d): even "
             "%d / %d / %d, odd %d / %d / %d" % (every["from"], BACKDROP_LIT, NEAR_BLACK_LIT,
                                                 *(p["even"] + p["odd"]))]
    if every["without"]:
        shown = every["without"][:most]
        lines.append("  frames without the backdrop (number at second: pixels lit): %s%s" % (
            ", ".join("%d at %.1f s: %d" % (f[1], f[0], f[2]) for f in shown),
            "" if len(shown) == len(every["without"]) else ", and %d more" % (len(every["without"]) - len(shown))))
    return lines


def table_text(name, settings, rows, order, report, extra=None):
    extra = extra or {}
    reached = report.get("summary", {}).get("reached", {})
    lines = ["port/menus path: %s" % name, ""]
    lines.append("settings: %s" % settings)
    lines.append("reached: %s frames presented (the last at %.1f s of the run), run read until %.1f s" % (
        reached.get("frames", "?"), reached.get("frames_last_changed") or 0, reached.get("seconds") or 0))
    ft = extra.get("frame time")
    if ft:
        lines.append("menu frame time (from 100 s on): median %.2f s, slowest tenth from %.2f s, slowest %.2f s "
                     "(%d frames)" % (ft["median"], ft["p90"], ft["slowest"], ft["frames"]))
    if extra.get("paused"):
        lines.append("the gate held the game %.1f s in all" % extra["paused"])
    if extra.get("taps") and extra["taps"].get("second") is not None and not extra.get("ready"):
        lines.append("held-back lines (taps, other pads): %d appended to the followed script at %.1f s of the run" % (
            len(extra["taps"].get("lines") or {}), extra["taps"]["second"]))
    if settings.get("level mark"):
        # a game-start script: the runtime's level lines and its mark
        if extra.get("runtime levels"):
            lines.append("the runtime's level starts (run second: level, how it counted it): %s" % ", ".join(
                "%.1f: level %d (%s)" % (at, n, "its tick count gone back: the last level's end not seen"
                                         if how == "tick back" else "the time globals seen set up")
                for at, n, how in extra["runtime levels"]))
        lines.append("steps in the game: %s" % level_mark_words(
            extra.get("runtime levels") or [], extra.get("mark"), extra.get("after mark", 0)))
        if settings.get("slack"):
            lines.append("slack: %g s more after each game's start and for its end than the script gives (--slack)" % settings["slack"])
    if settings.get("pace"):
        lines.append("pace: every wait of the script times %g (--pace)" % settings["pace"])
    if extra.get("ready"):
        lines.append(ready_words(extra["ready"]))
    if settings.get("draw frames"):
        lines.append("frames drawn: %s (--draw-frames; the others are played and not drawn)" % (
            "one every %s" % settings["draw frames"].replace("s", " s") if settings["draw frames"].endswith("s")
            else "one in %s" % settings["draw frames"]))
    if extra.get("saves"):
        lines.append("save folders on the writable drives (second: count): %s" % ", ".join(
            "%.1f: %d" % (at, n) for at, n in extra["saves"]))
    if extra.get("sessions"):
        lines.append("session manager (second: manager state / session state / countdown flag / members / "
                     "players; - none): %s" % (
            ", ".join("%.1f: %s" % (row[0], " / ".join("-" if v is None else str(v) for v in row[1:]))
                      for row in extra["sessions"])))
    if extra.get("slots"):
        lines.append("player slots (second: pads 1 to 4, the profile handle each signed-in slot holds, the "
                     "controller its sign-in profile names and its session user; - not signed in): %s" % ", ".join(
                         slots_words(row) for row in extra["slots"]))
    if extra.get("builtins"):
        at, got = extra["builtins"][-1]
        lines.append("built-in variants (the saved game cache, read at %.1f s; places count from 1 within an "
                     "engine, in the cache's order): %s" % (at, builtins_words(got)))
    if extra.get("facts"):
        lines.append("teams and the finish countdown (second: the session variant's engine and team bits, the "
                     "same of a variant under edit in the settings, each "
                     "pad's team/handicap, the session's player records (record member.slot team/handicap, "
                     "asked>set where the host set another, none: no team, * this copy's, h the host's, l the "
                     "leader's), the finish countdown, the tick, a game options screen's rows): %s" % (
                         ", ".join(facts_words(row) for row in extra["facts"])))
        lines += finish_lines(extra["facts"])
    lines += every_frame_lines(extra.get("every frame"))
    lines += measuring.lines(filter(measuring.finished, extra.get("settings") or []))
    lines += answer_lines(rows) + counting.frame_lines(rows)
    own, pictures = own_pictures(rows)
    if pictures:
        lines.append("pictures: %d of %d presses have one kept after the game read them; the others' next press came "
                     "first, and they are judged by the picture before" % (own, pictures))
    lines.append("stopped: %s" % (extra.get("stop") or stop_words(report)))
    if extra.get("wrong") is not None:
        lines.append("as the script is written: %s" % ("; ".join(["NO"] + extra["wrong"]) if extra["wrong"] else
                                                       "yes"))
    lines.append("")
    lines.append("presses (line, run second, step, expected screen, as expected (the screen the game read it on, "
                 "or on top when it came), on top when it came; the game's read; on top before the next press; "
                 "the row with the focus, counted from 1, and its list's rows; "
                 "the newest kept frame then: number, second, pixels not black, colours, checksum):")
    for r in rows:
        exp = r["expected"]
        exp = exp if exp in (None, "any") else "0x%x" % exp
        fr = r["frame"]
        lines.append("  line %-3s %7s  %-24s expected %-5s %-3s | before: %s" % (
            r["line"], "%.1f s" % r["run second"] if r["run second"] is not None else "?", r["step"], exp,
            r["as expected"], r["screen before"]))
        if r.get("row") or r.get("expected row"):
            lines.append("  %-47s focus: %s%s" % ("", row_words(*r["row"]) if r.get("row") else "no row read",
                                                  "" if not r.get("expected row") else ", expected %s: %s" % (
                                                      row_words(*r["expected row"]), r["row as expected"])))
        if extra.get("reads_known"):
            lines.append("  %-47s game: %s" % ("", read_words(r.get("read"), extra.get("names", {}))))
        lines.append("  %-47s after: %s%s" % ("", r["screen after"], "" if r.get("saves after") is None else
                                                 "; save folders %d" % r["saves after"]))
        if fr:
            lines.append("  %-47s frame %d at %.1f s, %d of %d lit, %d colours, %s" % (
                "", fr["number"], fr["second"], fr["lit"], fr["pixels"], fr["colours"], fr["crc"]))
        lines.append("  %-47s (%s)" % ("", r["note"]))
    lines.append("")
    lines.append("screens in order (second: windows from the top down):")
    for o in order:
        lines.append("  %7.1f s  %s" % (o["second"], o["screens"]))
    return "\n".join(lines) + "\n"


def fresh(path, since):
    return os.path.exists(path) and (since is None or os.path.getmtime(path) >= since)


# the runtime's line when the game asks for the dashboard (port/runtime's
# port_XLaunchNewImage: the port has none, so the program ends with status
# 0), in the run's standard error (link.py's run.log, which port/play
# copies beside its report)
DASHBOARD_RE = re.compile(r"port runtime: the game asked for the dashboard \(reason (?P<reason>\d+)[^)]*\): "
                          r"its (?P<page>[^;]+?) page")


def dashboard_ask(run_dir, since=None):
    """The dashboard the game asked for in the run ({reason, page}), or
    None (no such line, or no run log written since SINCE). A Windows run's
    standard error is port/winplay's stderr.txt."""
    path = next((p for p in (os.path.join(run_dir, n) for n in ("run.log", "stderr.txt")) if fresh(p, since)), None)
    if path is None:
        return None
    with open(path, encoding="latin-1") as f:
        m = DASHBOARD_RE.search(f.read())
    return {"reason": int(m.group("reason")), "page": m.group("page")} if m else None


def write_whole(path, text):
    """Writes TEXT to PATH so that a reader, or a runner stopped half way,
    never meets half a file: beside it first, then renamed into place."""
    part = "%s.part-%d-%d" % (path, os.getpid(), threading.get_ident())
    with open(part, "w") as f:
        f.write(text)
    os.replace(part, path)


def write_table(name, run_dir, out_dir, steps, settings, names, since=None, watched=None):
    """The path's table from port/play's run (its report, its progress
    table and link.py's watch table, when written since SINCE) and the
    runner's own readings (WATCHED: guard, seen, reads, paused); when the
    guard stopped the run, from the readings alone."""
    watched = watched or {}
    guard = watched.get("guard")
    seen = list(watched.get("seen") or [])
    reads = list(watched.get("reads") or [])
    saves = [tuple(x) for x in watched.get("saves") or []]
    sessions = [tuple(x) for x in watched.get("sessions") or []]
    slots = [list(x) for x in watched.get("slots") or []]
    every = every_frame_summary(watched.get("frames") or [])
    report = {}
    # a stopped run leaves no report of its own: any in the folder is older
    if not guard and fresh(os.path.join(run_dir, "report.json"), since):
        if settings.get("windows"):
            report = windows.read_report(run_dir)
        else:
            with open(os.path.join(run_dir, "report.json")) as f:
                report = json.load(f)
    watch = read_watch(os.path.join(run_dir, "watch.tsv")) \
        if not guard and fresh(os.path.join(run_dir, "watch.tsv"), since) else []
    if not watch and seen:
        watch = [(row[0], row[1], row[2] if len(row) > 2 else {}) for row in seen]
    progress = frames_presented(os.path.join(run_dir, "progress.tsv")) \
        if fresh(os.path.join(run_dir, "progress.tsv"), since) else []
    if guard:
        report.setdefault("summary", {})["stop"] = {"text": "the guard stopped the run at %.1f s of the game: "
                                                    "%s" % (guard["second"], guard_words(guard))}
    taps = watched.get("taps") or {}
    dashboard = dashboard_ask(run_dir, since) if not guard else None
    if dashboard is None and since is None:
        dashboard = watched.get("dashboard")
    known = watched.get("reads known")
    ready = watched.get("ready") or {}
    made = dict(m[:2] for m in ready.get("made", ()))
    for again in (False, True):
        rows = press_rows(report, watch, names, steps, reads, progress, saves, taps.get("lines"), known,
                          watched.get("focus") or (), made, ready.get("moves"))
        if again or not own_times(report, rows, made):
            break
    if watched.get("pictures") and not settings.get("draw frames"):
        answers(rows, watched.get("focus") or (), watch, watched["pictures"])
    kept = os.path.join(out_dir, name + FRAMES_KEPT)
    if watched.get("samples"):
        os.makedirs(out_dir, exist_ok=True)
        counting.write_samples(kept, watched["samples"])
    if settings.get("times") and os.path.exists(kept):
        counting.timed_presses(rows, sorted([f[0] for f in watched.get("focus") or ()] + [w[0] for w in watch]),
                               counting.read_samples(kept),
                               counting.read_parts(os.path.join(out_dir, name + PARTS_KEPT)))
    # the script's presses that never came: the run ended before them
    came = set(r["line"] for r in rows)
    missed = [{"line": s["line"], "note": s["note"]} for s in steps
              if s["action"] in ("press", "tap") and s["line"] not in came]
    order = screens_in_order(watch, names)
    # the runtime's own level lines and its making of the level mark (from
    # port/play's report; a table written again without one keeps the run's)
    levels_runtime = runtime_levels(report) or watched.get("runtime levels") or []
    mark = mark_made(report) or watched.get("mark")
    if mark and mark_made(report) and taps.get("lines"):
        mark["line"] = taps["lines"].get(str(mark["line"]), taps["lines"].get(mark["line"], mark["line"]))
    mark_line = next((s["line"] for s in steps if s["action"] == "mark"), None)
    after_mark = sum(1 for s in steps if mark_line is not None and s["line"] > mark_line
                     and s["action"] in ("press", "tap"))
    ft = None
    if progress:
        gaps = frame_intervals(progress, 100.0, gate_stops(reads, dpad_holds(steps)))
        if len(gaps) >= 10:
            gaps.sort()
            ft = {"frames": len(gaps) + 1, "median": gaps[len(gaps) // 2], "p90": gaps[int(len(gaps) * 0.9)],
                  "slowest": gaps[-1]}
    paused = round(sum(r.get("paused", 0.0) for r in reads), 1)
    os.makedirs(out_dir, exist_ok=True)
    data = {"name": name, "settings": settings, "presses": rows, "screens": order,
            "reached": report.get("summary", {}).get("reached", {}),
            "stop": stop_words(report) + ("" if not dashboard else
                                          "; the game asked for the dashboard's %s page (reason %d), which the "
                                          "port does not have, so the program ended with status 0" % (
                                              dashboard["page"], dashboard["reason"])),
            "dashboard": dashboard,
            "not made": missed, "reads known": bool(reads) if known is None else known,
            "no report": not guard and not report,
            "guard": guard, "seen": [[row[0], row[1], row[2] if len(row) > 2 else {}] for row in seen],
            "reads": reads, "saves": [list(x) for x in saves], "sessions": [list(x) for x in sessions],
            "slots": slots, "paused": paused, "frame time": ft, "frames": watched.get("frames"), "every frame": every,
            "taps": taps or None, "runtime levels": levels_runtime or None, "mark": mark,
            "focus": watched.get("focus"), "facts": watched.get("facts"), "builtins": watched.get("builtins"),
            "ended": watched.get("ended"), "ready": watched.get("ready"), "settings in the level": watched.get("settings"),
            "measurements": [s["note"] for s in steps if measuring.probe_name(s["note"])]}
    if data["ended"] and data["stop"].startswith(STILL_ENDED):
        data["stop"] += " at %.1f s: %s" % (data["ended"]["second"], data["ended"]["why"])
    data["wrong"] = path_faults(data)
    write_whole(os.path.join(out_dir, name + ".json"), json.dumps(data, indent=1, sort_keys=True))
    with io.StringIO() as f:
        f.write("line\trun second\tstep\texpected\ttop before\tas expected\ttop after\tframe\tframe second\t"
                "lit\tcolours\tchecksum\tread second\tread frame\tread on\tframes down\tmoves\tgate held\t"
                "saves after\trow\trows\trow as expected\tnote\n")
        for r in rows:
            fr = r["frame"] or {}
            rd = r.get("read") or {}
            f.write("\t".join(str(x) for x in (
                r["line"], "" if r["run second"] is None else "%.1f" % r["run second"], r["step"],
                "" if r["expected"] is None else (r["expected"] if r["expected"] == "any" else
                                                  "0x%x" % r["expected"]),
                "" if r["top before"] is None else "0x%x" % r["top before"], r["as expected"],
                "" if r["top after"] is None else "0x%x" % r["top after"], fr.get("number", ""),
                "" if "second" not in fr else "%.1f" % fr["second"], fr.get("lit", ""),
                fr.get("colours", ""), fr.get("crc", ""),
                "" if "second" not in rd else "%.1f" % rd["second"],
                "" if rd.get("frame") is None else rd["frame"],
                "" if rd.get("on") is None else "0x%x" % rd["on"], rd.get("most", ""), rd.get("moves", ""),
                "" if not rd.get("paused") else "%.1f" % rd["paused"],
                "" if r.get("saves after") is None else r["saves after"],
                "" if not r.get("row") else r["row"][0], "" if not r.get("row") or r["row"][1] is None else r["row"][1],
                r.get("row as expected", "-"), r["note"])) + "\n")
        write_whole(os.path.join(out_dir, name + ".tsv"), f.getvalue())
    text = table_text(name, settings, rows, order, report, {"frame time": ft, "paused": paused,
                                                            "reads_known": bool(reads), "names": names,
                                                            "saves": saves, "sessions": sessions,
                                                            "slots": slots, "every frame": every, "taps": taps,
                                                            "runtime levels": levels_runtime, "mark": mark,
                                                            "after mark": after_mark,
                                                            "facts": watched.get("facts"),
                                                            "builtins": watched.get("builtins"),
                                                            "stop": data["stop"], "wrong": data["wrong"],
                                                            "ready": data["ready"],
                                                            "settings": data["settings in the level"]})
    write_whole(os.path.join(out_dir, name + ".txt"), text)
    return data, text


# a picture with less than one pixel in BLACK_PART lit is a black one: every
# menu screen draws over the 3D backdrop or a full picture of its own
BLACK_PART = 300


def black_presses(presses):
    """The presses that left a black picture. A level fades in from black,
    and the newest picture before the first step in it can be of that fade:
    a press that took the last screen away for a level is held to the
    picture after the next press instead, when there is one."""
    def is_black(r):
        frame = r.get("frame") or {}
        return frame.get("lit", 0) * BLACK_PART < frame.get("pixels", 0)
    out = []
    for i, r in enumerate(presses):
        began = r.get("top before") is not None and r.get("top after") is None
        after = presses[i + 1] if began and i + 1 < len(presses) else {}
        if is_black(r) and (not after.get("frame") or is_black(after)):
            out.append(r)
    return out


def path_faults(d):
    """Everything in a path's table that says its run did not go as its
    script is written, in words (none: the path is good): how the run
    ended, the presses that never came, the ones the game did not read or
    read on another screen, a d-pad press that moved more than once, and
    the screen the run ended on (the last press's own result)."""
    out = []
    if d.get("no report"):
        out.append("the run left no report")
    elif d.get("guard"):
        out.append("the guard stopped the run at %.1f s: %s" % (d["guard"]["second"], guard_words(d["guard"])))
    elif str(d["settings"].get("ends")).startswith(ENDS_DASHBOARD):
        asked = (d.get("dashboard") or {}).get("reason")
        if asked != int(d["settings"]["ends"][len(ENDS_DASHBOARD):]):
            out.append("the run did not end by asking for the dashboard with reason %s: %s" % (
                d["settings"]["ends"][len(ENDS_DASHBOARD):], d["stop"]))
    elif (d.get("ended") or {}).get("stopped"):
        pass                    # (the script's own last step stopped the program)
    elif d["stop"].startswith(STILL_ENDED) and d.get("ended"):
        # --ready: the runner ended it after its group's last step, or early
        if not d["ended"].get("whole"):
            out.append("the runner ended the run early: %s" % d["ended"]["why"])
    elif not d["stop"].startswith(STILL_GOING):
        out.append("the run did not last to its time limit: %s" % d["stop"])
    missed = d.get("not made") or []
    if missed:
        out.append("%d press%s never came, the first line %s (%s)" % (
            len(missed), "" if len(missed) == 1 else "es", missed[0]["line"], missed[0]["note"]))
    if d["presses"] and not d.get("reads known", bool(d.get("reads"))):
        out.append("the runner read no button counts, so nothing shows that the game read the presses")
    bad = [r for r in d["presses"] if r["as expected"] in ("no", "no screen read", "not read")]
    if bad:
        r = bad[0]
        out.append("%d press%s not read, or read on another screen, the first line %s (%s): %s; on top when it "
                   "came %s" % (len(bad), "" if len(bad) == 1 else "es", r["line"], r["note"], r["as expected"],
                                r["screen before"]))
    off = [r for r in d["presses"] if r.get("row as expected") in ("no", "no row read") and r not in bad]
    if off:
        r = off[0]
        out.append("%d press%s on another row, or in a list of another length, the first line %s (%s): the script "
                   "names %s, the game had %s" % (
                       len(off), "" if len(off) == 1 else "es", r["line"], r["note"], row_words(*r["expected row"]),
                       row_words(*r["row"]) if r.get("row") else "none that could be read"))
    twice = [r for r in d["presses"] if (r.get("read") or {}).get("moves", 1) > 1]
    if twice:
        out.append("%d d-pad press%s moved more than once, the first line %s (%s)" % (
            len(twice), "" if len(twice) == 1 else "es", twice[0]["line"], twice[0]["note"]))
    # (a screen can be open and read its presses with nothing drawn)
    black = black_presses(d["presses"])
    if black:
        out.append("%d press%s left a black picture, the first line %s (%s)" % (
            len(black), "" if len(black) == 1 else "es", black[0]["line"], black[0]["note"]))
    # what the settings did in the level (settings.py)
    measured = d.get("settings in the level") or []
    asked = [name for name in map(measuring.probe_name, d.get("measurements") or []) if name != PROGRAM_STOPS]
    done = [g for g in measured if measuring.finished(g)]
    if len(done) < len(asked):
        out.append("%d of %d measurements of the settings were not finished" % (len(asked) - len(done), len(asked)))
    out += measuring.wrongs(filter(measuring.finished, measured))
    ends = d["settings"].get("ends")
    if isinstance(ends, int) and not (d.get("ended") or {}).get("stopped"):
        last = d["screens"][-1] if d["screens"] else {"top": None, "screens": "no screen read"}
        if last["top"] != ends:
            out.append("the run ended on another screen than 0x%x: %s" % (ends, last["screens"]))
    return out


# a screen's picture (--pictures): the newest kept one before a press that
# found the screen on top, taken at least this many seconds after the step
# before the press was read, so that the screen is up and still
PICTURE_AFTER = 1.0


def keep_pictures(data, run_dir, folder):
    """Copies, for each press of a path's table that found its screen on top,
    the newest frame kept before the game read it, to FOLDER as
    PATH-LINE-SCREEN.bmp: the picture that press's own screen was drawn as,
    with the row the press was for in the focus. The same path played on two
    programs gives pictures of the same names. Returns how many it kept."""
    try:
        with open(os.path.join(run_dir, "report.json")) as f:
            frames = sorted((x["second"], x["number"]) for x in json.load(f).get("frames") or [])
    except (OSError, ValueError, KeyError):
        return 0
    os.makedirs(folder, exist_ok=True)
    kept, last = 0, 0.0
    for r in data["presses"]:
        read = r.get("read") or {}
        at = read.get("second")
        if at is None or read.get("on") is None:
            continue
        fit = [n for second, n in frames if last + PICTURE_AFTER <= second < at]
        last = at
        if fit:
            shutil.copyfile(os.path.join(run_dir, "frames", "frame-%06d.bmp" % fit[-1]), os.path.join(
                folder, "%s-%03d-0x%x.bmp" % (data["name"], r["line"], read["on"])))
            kept += 1
    return kept


def summary_text(results):
    lines = ["port/menus: every path", ""]
    for d in results:
        rows = d["presses"]
        good = sum(1 for r in rows if r["as expected"] == "yes")
        named = sum(1 for r in rows if r["as expected"] != "-") + len(d.get("not made") or [])
        tops = []
        for o in d["screens"]:
            if o["top"] is not None and (not tops or tops[-1] != o["top"]):
                tops.append(o["top"])
        reached = d.get("reached", {})
        held = [r for r in rows if r.get("expected row")]
        lines.append("%s: %d of %d presses on the screen named%s; tops in order: %s; frames %s, the last at "
                     "%.1f s; %s" % (d["name"], good, named, "" if not held else ", %d of %d on the row named" % (
                                         sum(1 for r in held if r["row as expected"] == "yes"), len(held)),
                                     " > ".join("0x%x" % t for t in tops) or "none",
                                     reached.get("frames", "?"), reached.get("frames_last_changed") or 0,
                                     d["stop"]))
        dpad = [r for r in rows if r["step"].split()[0] in DPAD]
        if dpad and d.get("reads"):
            moves = [(r.get("read") or {}).get("moves", 0) for r in dpad]
            lines.append("    d-pad presses: %d moved once, %d not read, %d moved more than once; the gate held "
                         "the game %.1f s" % (moves.count(1), moves.count(0), sum(1 for m in moves if m > 1),
                                             d.get("paused") or 0.0))
        if d.get("saves"):
            lines.append("    save folders over the run: %s" % " > ".join(str(n) for _, n in d["saves"]))
        every = d.get("every frame")
        if every:
            p = every["parity"]
            lines.append("    every frame: %d read (%d to %d, %d not read); from %g s on without the backdrop: "
                         "%d of %d even, %d of %d odd" % (every["read"], every["first"], every["last"],
                                                          every["missed"], every["from"], p["even"][1] + p["even"][2],
                                                          sum(p["even"]), p["odd"][1] + p["odd"][2], sum(p["odd"])))
        lines += ["    WRONG: " + words for words in path_faults(d)]
    good = sum(1 for d in results if not path_faults(d))
    lines.append("%d of %d paths went as their scripts are written" % (good, len(results)))
    return "\n".join(lines) + "\n"


# ---------------------------------------------------------------- the watch, the guard and the gate

def symbol_address(image, name=MANAGER):
    """A global's address in the run image (nm; link.py writes a Microsoft
    name's '@' as '~~'), or None."""
    wanted = re.compile(r"^\??%s(?:$|[^\w])" % re.escape(name))
    for address, symbol in image_data_symbols(image):
        if wanted.match(symbol):
            return address
    return None


def image_data_symbols(image):
    """The run image's data symbols, [(address, name)], from one nm for
    every name a run looks up (a run needs eleven, and a busy machine takes
    half a second an nm: the readings began seconds late); read again when
    the image is another file or was linked again."""
    try:
        now = os.stat(image)
        path, key = os.path.abspath(image), (now.st_mtime_ns, now.st_size, now.st_ino)
        kept = IMAGE_SYMBOLS.get(path)
        if kept is not None and kept[0] == key:
            return kept[1]
        out = subprocess.run(["nm", image], capture_output=True, text=True, errors="replace").stdout
    except OSError:
        return []
    found = [(int(parts[0], 16), parts[2]) for parts in map(str.split, out.splitlines())
             if len(parts) == 3 and parts[1] in "BbDd"]
    if found:
        # one entry an image, set whole: --parallel's threads read several
        IMAGE_SYMBOLS[path] = (key, found)
    return found


IMAGE_SYMBOLS = {}    # the image's path -> (its change time, size and file, its data symbols)


def descendants(pid):
    """Every process below PID (from /proc's parent links)."""
    children = {}
    for entry in os.listdir("/proc"):
        if not entry.isdigit():
            continue
        try:
            with open("/proc/%s/stat" % entry) as f:
                stat = f.read()
            ppid = int(stat[stat.rindex(")") + 2:].split()[1])
        except (OSError, ValueError, IndexError):
            continue
        children.setdefault(ppid, []).append(int(entry))
    out, todo = [], [pid]
    while todo:
        for c in children.get(todo.pop(), []):
            out.append(c)
            todo.append(c)
    return out


def find_game(pid, image):
    real = os.path.realpath(image)
    for p in descendants(pid):
        try:
            if os.path.realpath("/proc/%d/exe" % p) == real:
                return p
        except OSError:
            continue
    return None


def process_start(pid):
    """The wall-clock second PID started (its start in clock ticks since
    boot, from /proc), or None."""
    try:
        with open("/proc/%d/stat" % pid) as f:
            stat = f.read()
        ticks = int(stat[stat.rindex(")") + 2:].split()[19])
        since_boot = time.clock_gettime(time.CLOCK_BOOTTIME)
    except (OSError, ValueError, IndexError, AttributeError):
        return None
    return time.time() - (since_boot - ticks / float(os.sysconf("SC_CLK_TCK")))


def read_word(mem, addr, size=4):
    try:
        mem.seek(addr)
        raw = mem.read(size)
    except (OSError, ValueError, OverflowError):
        return None
    return int.from_bytes(raw, "little") if len(raw) == size else None


def read_screens(mem, base):
    """Each window's screen id and each dialog window's dialog id (or a
    variant settings screen's category or setting, SCREEN_DETAILS), read
    from the running game's memory: ({window: screen id}, {window: dialog
    id or detail}), or None when the memory cannot be read."""
    screens, dialogs = {}, {}
    for window, off in WINDOWS:
        ptr = read_word(mem, base + off)
        if ptr is None:
            return None
        if ptr:
            sid = read_word(mem, ptr + SCREEN_ID)
            if sid is not None:
                screens[window] = sid
                if (window, off) in DIALOG_WINDOWS and sid in DIALOG_SCREENS:
                    did = read_word(mem, ptr + DIALOG_ID)
                    if did is not None:
                        dialogs[window] = did
                elif sid in SCREEN_DETAILS:
                    detail = read_word(mem, ptr + SCREEN_DETAILS[sid][0])
                    if detail is not None:
                        dialogs[window] = detail
    return screens, dialogs


def read_page(mem, base):
    """The page a results screen on top shows, 1 to 6, or None."""
    for _, off in WINDOWS:
        screen = read_word(mem, base + off)
        if screen:
            return playing.results_page(mem, screen) if read_word(mem, screen + SCREEN_ID) in playing.RESULTS else None
    return None


def read_pool_row(mem, pool, datum):
    """The row DATUM is in a record pool and the pool's rows: (row counted
    from 1 or 0 for no datum, rows), or None when the memory cannot be read
    or the pool does not hold the datum (it is being rebuilt)."""
    maximum = read_word(mem, pool + POOL_MAXIMUM)
    high = read_word(mem, pool + POOL_HIGH_WATER)
    bitmap = read_word(mem, pool + POOL_BITMAP)
    if maximum is None or high is None or not bitmap or not 0 <= high <= maximum <= POOL_ROWS_MAX:
        return None
    used = 0
    for i in range((high + 31) // 32):
        word = read_word(mem, bitmap + 4 * i)
        if word is None:
            return None
        used |= word << (32 * i)
    used &= (1 << high) - 1
    rows = bin(used).count("1")
    if datum == 0xffffffff:
        return 0, rows
    index = datum & 0xffff
    size = read_word(mem, pool + POOL_SIZE)
    data = read_word(mem, pool + POOL_DATA)
    if not size or not data or not used >> index & 1 or read_word(mem, data + size * index, 2) != datum >> 16:
        return None
    return bin(used & ((1 << index) - 1)).count("1") + 1, rows


def read_focus(mem, base):
    """The row that has the focus on the screen on top: [window, screen id,
    row counted from 1, rows], with row 0 when the screen's focus is on no
    row (the sign-in screen, a list with nothing in it) and rows None when it
    is on no list; or None when the memory cannot be read or
    was caught while the screen changed."""
    for window, off in WINDOWS:
        screen = read_word(mem, base + off)
        if screen is None:
            return None
        if screen:
            break
    else:
        return None
    sid = read_word(mem, screen + SCREEN_ID)
    widget = read_word(mem, base + off + WINDOW_FOCUS)
    chain = []
    while widget and widget != screen and len(chain) < WIDGET_DEPTH:
        chain.append((widget, read_word(mem, widget + WIDGET_TYPE)))
        widget = read_word(mem, widget + WIDGET_PARENT)
    if sid is None or (chain and widget != screen):
        return None
    for i, (widget, kind) in enumerate(chain):
        parent = chain[i + 1][0] if i + 1 < len(chain) else screen
        if kind == WIDGET_ITEM:
            pool = read_word(mem, parent + LIST_DATA) if parent != screen else None
            datum = read_word(mem, widget + ITEM_DATUM)
            if pool is None or datum is None:
                return None
            if pool:
                got = read_pool_row(mem, pool, datum)
                return None if got is None else [window, sid, got[0], got[1]]
        if kind in (WIDGET_ITEM, WIDGET_BUTTON):
            row = rows = 0
            other = read_word(mem, parent + WIDGET_CHILD)
            for _ in range(WIDGETS_MAX):
                if not other:
                    break
                if read_word(mem, other + WIDGET_TYPE) == kind:
                    rows += 1
                    if other == widget:
                        row = rows
                other = read_word(mem, other + WIDGET_NEXT)
            return [window, sid, row, rows] if row else None
    return [window, sid, 0, None]


def read_session(mem, base):
    """The session manager's reading: (manager state, session state,
    countdown flag, members, players), with None for what it does not hold
    (no manager yet, no session), or None when the memory cannot be read.
    Members and players are the session's membership counts (a member is a
    machine: a system link host with one guest in its lobby reads 2 and
    2)."""
    initialized = read_word(mem, base + MANAGER_INITIALIZED, 1)
    if initialized is None:
        return None
    if not initialized:
        return (None, None, None, None, None)
    state = read_word(mem, base + MANAGER_STATE)
    session = read_word(mem, base + MANAGER_SESSION)
    if state is None or session is None:
        return None
    if not session:
        return (state, None, None, None, None)
    sstate = read_word(mem, session + SESSION_STATE)
    flag = read_word(mem, session + SESSION_COUNTDOWN, 1)
    if sstate is None or flag is None:
        return (state, None, None, None, None)
    if sstate >= 0x80000000:
        sstate -= 1 << 32
    members = read_word(mem, session + SESSION_MEMBERS)
    players = read_word(mem, session + SESSION_PLAYERS)
    return (state, sstate, flag, members, players)


def read_members(mem, base):
    """Who is in the session: how many machines and players, and whether this
    copy hosts and leads it; None with no session."""
    reading = read_session(mem, base) if base is not None else None
    session = read_word(mem, base + MANAGER_SESSION) if reading and reading[1] is not None else None
    who = read_session_players(mem, session) if session and reading[1] in SESSION_LIVE else None
    return who and {"members": reading[3], "players": reading[4], "hosts": who["own"] == who["host"],
                    "leads": who["own"] == who["leader"]}


def signed(value):
    """A 32-bit word read from the game as a signed long (NONE is -1)."""
    return value - (1 << 32) if value is not None and value >= 0x80000000 else value


def read_slots(mem, base):
    """The player slots' reading: for each of the four pads, when its slot
    is signed in, (profile handle, its sign-in profile object's
    controller, its session user), else None; None when the memory cannot
    be read."""
    out = []
    for pad in range(SLOT_COUNT):
        slot = base + pad * SLOT_SIZE
        flags = read_word(mem, slot + SLOT_FLAGS)
        if flags is None:
            return None
        if not flags & SLOT_SIGNED_IN:
            out.append(None)
            continue
        handle = read_word(mem, slot + SLOT_PROFILE)
        owner = read_word(mem, slot + SLOT_OWNER)
        user = read_word(mem, slot + SLOT_SESSION_USER)
        if handle is None or owner is None or user is None:
            return None
        out.append((handle, signed(owner), signed(user)))
    return tuple(out)


def slot_handle(entry):
    """A slot reading's profile handle (a table before the owner and the
    session user were read kept the handle alone)."""
    return entry if entry is None or isinstance(entry, int) else entry[0]


def slots_words(row):
    """One reading of the player slots in words: each pad's profile handle
    (hex) with the controller its sign-in profile names and its session
    user, or '-', and which pads hold one handle."""
    words = []
    for entry in row[1:]:
        if entry is None:
            words.append("-")
        elif isinstance(entry, int):
            words.append("0x%x" % entry)
        else:
            words.append("0x%x (controller %d, session user %d)" % tuple(entry))
    text = " ".join(words)
    handles = [slot_handle(x) for x in row[1:]]
    same = {}
    for pad, h in enumerate(handles, 1):
        if h is not None:
            same.setdefault(h, []).append(pad)
    shared = [pads for pads in same.values() if len(pads) > 1]
    for pads in shared:
        text += " (pads %s hold one handle)" % " and ".join(str(x) for x in pads)
    return "%.1f: %s" % (row[0], text)


def session_start(reading):
    """The guard's words when a session reading shows a game start asked
    for: the session's countdown flag set while the session is live, or the
    manager past its pre-game state; None otherwise."""
    if not reading:
        return None
    state, sstate, flag = reading[:3]
    if state in START_STATES:
        return "the session manager went to its %s state (%d)" % (START_STATES[state], state)
    if flag and sstate in SESSION_LIVE:
        return "the lobby's start: the session's countdown flag was set (session state %d)" % sstate
    return None


def guard_words(guard):
    """What the guard saw, in words, for a stop of either kind (a table from
    before the session guard has only the screen)."""
    if guard.get("text"):
        return guard["text"]
    return "%s (0x%x) opened" % (guard["what"], guard["screen"])


def read_counts(mem, base):
    """{(gamepad, button): frames down} for the buttons the scripts press,
    or None when the memory cannot be read."""
    try:
        mem.seek(base + INPUT_STATES)
        raw = mem.read(INPUT_PADS * INPUT_STATE_SIZE)
    except (OSError, ValueError, OverflowError):
        return None
    if len(raw) != INPUT_PADS * INPUT_STATE_SIZE:
        return None
    counts = {}
    for pad in range(INPUT_PADS):
        for button, off in READ_BUTTONS.items():
            counts[(pad, button)] = raw[pad * INPUT_STATE_SIZE + off]
    return counts


def read_level(mem, base):
    """The time globals' reading: (active, tick), or None before the game
    has made them (its pointer still null) or when memory cannot be read."""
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
    """A game options screen's rows (OPTION_SCREENS): (category, [setting
    index of each row, None for a row without a descriptor]), or None
    when the list is not built yet or the memory cannot be read."""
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


def signed_byte(value):
    """A byte read from the game as a signed char (NONE is -1)."""
    return value - 0x100 if value is not None and value >= 0x80 else value


def read_session_players(mem, session):
    """The session's player records in use: {'own': this copy's member, 'host':
    the host's member, 'leader': the leader's member, 'players': [[record,
    member, slot, team asked, handicap asked, team set, handicap set], ...]},
    the asked values from the block the player's own copy sent and the set ones
    from the block the host set (a team is NONE, -1, for no team); or None when
    the memory cannot be read."""
    mask = read_word(mem, session + SESSION_PLAYER_MASK)
    own = read_word(mem, session + SESSION_OWN_MEMBER)
    host = read_word(mem, session + SESSION_HOST_MEMBER)
    leader = read_word(mem, session + SESSION_LEADER_MEMBER)
    if mask is None or own is None or host is None or leader is None:
        return None
    players = []
    for i in range(PLAYER_RECORD_COUNT):
        if not mask & (1 << i):
            continue
        record = session + SESSION_PLAYER_RECORDS + i * PLAYER_RECORD_SIZE
        row = [i, signed(read_word(mem, record + PLAYER_RECORD_MEMBER)),
               signed(read_word(mem, record + PLAYER_RECORD_SLOT))]
        for block in (PLAYER_RECORD_ASKED, PLAYER_RECORD_SET):
            row.append(signed_byte(read_word(mem, record + block + PROPERTIES_TEAM, 1)))
            row.append(read_word(mem, record + block + PROPERTIES_HANDICAP, 1))
        if any(v is None for v in row):
            return None
        players.append(row)
    return {"own": signed(own), "host": signed(host), "leader": signed(leader), "players": players}


def session_players_words(got):
    """The session's player records in words: each record in use with its
    member and slot, the team and the handicap as asked and as set (one
    number when both agree; 'none' for no team), '*' for this copy's own
    players, 'h' for the host's and 'l' for the leader's (none
    in a reading that has no leader)."""
    def pair(asked, set_, team=False):
        def word(v):
            return "none" if team and v == -1 else str(v)
        return word(asked) if asked == set_ else "%s>%s" % (word(asked), word(set_))
    words = []
    for record, member, slot, t_asked, h_asked, t_set, h_set in got["players"]:
        marks = ("*" if member == got["own"] else "") + ("h" if member == got["host"] else "") + \
            ("l" if member == got.get("leader") else "")
        words.append("%d %d.%d %s/%s%s" % (record, member, slot, pair(t_asked, t_set, True), pair(h_asked, h_set),
                                           " " + marks if marks else ""))
    return " | ".join(words) if words else "none"


def read_facts(mem, addrs, windows=None):
    """What the game holds about a game's teams: a dict with
    'session players' (read_session_players of a live session,
    else None), 'edited variant' (the [engine, team bits] of the
    variant the settings edit, while one of EDIT_SCREENS is on top of a
    window and no session is live, else None),
    'variant' (the session variant's [engine, team bits] or None),
    'players' (for each of the four slots, [team, handicap] when signed in,
    else None), 'finish' ([flag, ticks left] of the finish countdown, or
    None before the game options exist), 'tick' (the time globals' tick
    count, or None) and 'options' ([window, category, [setting indices]] of
    a game options screen on top in a window, or None). ADDRS maps the
    globals' names to their addresses (None when the image lacks one);
    WINDOWS is the window manager's address, for the options screen."""
    out = {"variant": None, "players": None, "finish": None, "tick": None, "options": None,
           "session players": None, "edited variant": None}
    sess = addrs.get(SESSION_MANAGER)
    if sess is not None and read_word(mem, sess + MANAGER_INITIALIZED, 1):
        session = read_word(mem, sess + MANAGER_SESSION)
        if session:
            sstate = signed(read_word(mem, session + SESSION_STATE))
            engine = read_word(mem, session + SESSION_VARIANT + VARIANT_ENGINE)
            flags = read_word(mem, session + SESSION_VARIANT + VARIANT_FLAGS)
            if sstate is not None and 2 < sstate <= 8 and engine is not None and flags is not None:
                out["variant"] = [signed(engine), variant_bits(flags)]
            if sstate is not None and 2 < sstate <= 8:
                out["session players"] = read_session_players(mem, session)
    slots = addrs.get(PLAYER_SLOTS)
    if slots is not None:
        players = []
        for pad in range(SLOT_COUNT):
            slot = slots + pad * SLOT_SIZE
            flags = read_word(mem, slot + SLOT_FLAGS)
            if flags is None:
                players = None
                break
            if not flags & SLOT_SIGNED_IN:
                players.append(None)
                continue
            team = read_word(mem, slot + SLOT_TEAM)
            handicap = read_word(mem, slot + SLOT_HANDICAP)
            players.append(None if team is None or handicap is None else [signed(team), signed(handicap)])
        out["players"] = players
    options = addrs.get(GAME_OPTIONS)
    ptr = read_word(mem, options) if options is not None else None
    if ptr:
        flag = read_word(mem, ptr + FINISH_FLAG, 1)
        left = read_word(mem, ptr + FINISH_TICKS)
        if flag is not None and left is not None:
            out["finish"] = [flag, signed(left)]
    timeg = addrs.get(TIME_GLOBALS)
    level = read_level(mem, timeg) if timeg is not None else None
    if level is not None:
        out["tick"] = level[1]
    base = addrs.get(MANAGER)
    if base is not None:
        editing = False
        for window, off in WINDOWS:
            screen = read_word(mem, base + off)
            if not screen:
                continue
            sid = read_word(mem, screen + SCREEN_ID)
            if sid in EDIT_SCREENS:
                editing = True
            if sid in OPTION_SCREENS:
                got = read_option_rows(mem, screen, addrs.get(TAGS))
                if got is not None:
                    out["options"] = [window, got[0], got[1]]
                break
        if editing and out["variant"] is None:
            engine = read_word(mem, base + EDITED_VARIANT + VARIANT_ENGINE)
            flags = read_word(mem, base + EDITED_VARIANT + VARIANT_FLAGS)
            if engine is not None and flags is not None:
                out["edited variant"] = [signed(engine), variant_bits(flags)]
    return out


def facts_key(facts):
    """What a facts reading is compared by: all but the tick count, and the
    finish countdown as its flag and whether it has run out."""
    finish = facts.get("finish")
    return (json.dumps(facts.get("variant")), json.dumps(facts.get("players")), json.dumps(facts.get("options")),
            None if finish is None else (finish[0], finish[1] == 0),
            json.dumps(facts.get("session players"), sort_keys=True), json.dumps(facts.get("edited variant")))


def write_memory(pid, at, data):
    """Puts DATA at address AT of the process PID (for the one measurement
    that has a value no menu offers: settings.py)."""
    with open("/proc/%d/mem" % pid, "r+b", buffering=0) as mem:
        mem.seek(at)
        mem.write(data)


def read_builtins(mem, addrs):
    """The saved game cache's built-in variants: [[file type, engine, team
    bits], ...] in the cache's order (profiles, file type 0, left out), or
    None before the cache exists or when the memory cannot be read."""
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
        engine = read_word(mem, entry + BUILTIN_DATA + VARIANT_ENGINE)
        flags = read_word(mem, entry + BUILTIN_DATA + VARIANT_FLAGS)
        if kind is None or engine is None or flags is None:
            return None
        if kind:
            out.append([signed(kind), signed(engine), variant_bits(flags)])
    return out


def builtins_words(builtins):
    """The built-in variants in counts: how many of each engine, and the
    places (1 for the first of its engine, in the cache's order) of those
    with each team bit set."""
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


# The kept cache (port/play's --cache NAME: the game's drives z: and n:
# under build/play/cache/NAME) holds, beside the map copies, the console's
# preferences on z: (z:\preferences.dat, src/saved_preferences.cpp), where
# session_lobby_set_variant keeps the name of the session's last game variant
# (global_preferences_set_game_variant_name) when a game starts. A run that finds it has its lobby
# opened on the last run's game type, and its game types list focused there,
# so a script's moves would pick another type. So before each
# run that keeps a cache the runner deletes that one file (never a map
# copy, and never while another run holds the cache's lock): each run's
# lobby starts from the game's own defaults.
PREFERENCES_FILE = ("z", "preferences.dat")
# port/play has the deletion as its own option, --forget-preferences, done once the
# run holds the cache's lock, and a second one, --freeze-preferences, which
# gives every run the preferences file an earlier run left (saved beside the
# cache's drives the first time) and so keeps the map copies:
# the game's start-up deletes all six copies when the file is gone
# (its stored language and version go with it), so a reset run copies its
# maps again. What a run does with a kept cache's preferences is the
# runner's --preferences, or a script's own on its settings line:
#   reset   the file is deleted before the run (the default: each lobby
#           starts from the game's defaults; the maps are copied again):
#           port/play's --forget-preferences when the harness has it, else
#           the runner's own deletion
#   frozen  port/play's --freeze-preferences: the map copies stay, and the
#           lobby opens as the saved file has it (the last game type of the
#           run that left it), the same in every run after
#   kept    nothing is done: the file is the last run's
PREFERENCES = ("reset", "frozen", "kept")
PLAY_FORGET = ("--forget-preferences", "forget_preferences")
PLAY_FREEZE = ("--freeze-preferences", "freeze_preferences")
# port/play's own words for what it did, in its report's settings
PLAY_PREFERENCES = "cache_preferences"


def play_has(play, command, function):
    """Whether the harness the runner calls (COMMAND, a run.py) has
    FUNCTION: only when it is the file the module PLAY was read from (a
    stand-in for the harness, or an older reader, takes no such option)."""
    try:
        same = os.path.samefile(getattr(play, "__file__", None) or "", command)
    except (OSError, TypeError, ValueError):
        same = False
    return same and callable(getattr(play, function, None))


def preferences_plan(mode, play, command):
    """What a run that keeps a cache does about its preferences: (the
    option port/play gets or None, whether the runner deletes the file
    itself, a problem or None)."""
    if mode not in PREFERENCES:
        return None, False, "--preferences takes %s" % ", ".join(PREFERENCES)
    if mode == "kept":
        return None, False, None
    if mode == "frozen":
        if not play_has(play, command, PLAY_FREEZE[1]):
            return None, False, ("--preferences frozen needs port/play's %s" % PLAY_FREEZE[0])
        return PLAY_FREEZE[0], False, None
    if play_has(play, command, PLAY_FORGET[1]):
        return PLAY_FORGET[0], False, None
    return None, True, None


def play_preferences(run_dir, since=None):
    """port/play's own words for what it did with the kept preferences
    file, from the run's report (None without a fresh one)."""
    path = os.path.join(run_dir, "report.json")
    if not fresh(path, since):
        return None
    try:
        with open(path) as f:
            return (json.load(f).get("settings") or {}).get(PLAY_PREFERENCES)
    except (OSError, ValueError):
        return None


def reset_preferences(play_out, cache, play=None):
    """Deletes a kept cache's preferences file before a run: 'reset' when
    one was deleted, 'none kept' when there was none, 'in use' when another
    run holds the cache's lock (nothing deleted)."""
    folder = os.path.join(play_out, "cache", cache)
    lock = folder + ".lock"
    holder = None
    if os.path.isdir(lock):
        if play is not None and hasattr(play, "lock_holder"):
            holder = play.lock_holder(lock)
        else:
            holder = True
    if holder:
        return "in use"
    path = os.path.join(folder, *PREFERENCES_FILE)
    if not os.path.isfile(path):
        return "none kept"
    os.unlink(path)
    return "reset"


def finish_lines(facts):
    """The finish countdown in the facts: each time it came on (second,
    tick, ticks left) and ran out (second, tick), with the players' slots
    signed in just before it came on."""
    out, on = [], None
    for at, f in facts:
        finish = f.get("finish")
        if finish is None:
            continue
        if finish[0] and on is None:
            on = (at, f.get("tick"), finish[1])
        elif finish[0] and finish[1] == 0 and on is not None and len(on) == 3:
            out.append("finish countdown: on at %.1f s (tick %s, %d ticks left), ran out at %.1f s (tick %s): "
                       "%.1f s" % (on[0], on[1], on[2], at, f.get("tick"), at - on[0]))
            on = on + (at,)
        elif not finish[0]:
            if on is not None and len(on) == 3:
                out.append("finish countdown: on at %.1f s (tick %s, %d ticks left), off again at %.1f s" % (
                    on[0], on[1], on[2], at))
            on = None
    if on is not None and len(on) == 3:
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


def dpad_moves(most):
    """The focus moves a d-pad press made, from the most frames the game
    counted it down: one on the first read, none on the second, one on
    each read from the third (controller_button_is_repeating, controller_send_direction_event at a frame
    of 250 ms or more)."""
    if not most:
        return 0
    return 1 if most <= 2 else most - 1


def kept_table(path):
    """A path's last table (its .json), or {} when it has none that
    reads."""
    try:
        with open(path) as f:
            d = json.load(f)
    except (OSError, ValueError):
        return {}
    return d if isinstance(d, dict) else {}


# the runner's own readings in a table, which --table-only writes again
READINGS = ("guard", "reads", "reads known", "saves", "sessions", "slots", "frames", "taps", "dashboard",
            "runtime levels", "mark", "focus", "facts", "builtins", "ended", "ready")


def kept_readings(table):
    """The runner's own readings kept in a path's TABLE (kept_table), as
    run_watched gives them, so --table-only can write the table again
    without the run's files."""
    watched = dict((key, table[key]) for key in READINGS if table.get(key) is not None)
    seen = [(row[0], dict(row[1]), dict(row[2]) if len(row) > 2 else {}) for row in table.get("seen") or []]
    if not seen and table.get("guard"):
        # a table from before the readings were kept: back from its words
        for o in table.get("screens", []):
            seen.append((o["second"], dict((w, int(i, 16)) for w, i in
                                           re.findall(r"(\S+) \w+ \((0x[0-9a-f]+)\)", o["screens"])), {}))
    watched["seen"] = seen
    return watched


# set by SIGTERM (stop_on_term): every run in progress ends the way the
# guard ends one, and no new run starts
STOPPING = threading.Event()


def stop_on_term(signum, frame):
    """SIGTERM to the runner: each watched run lets its game go on (a gate's
    stop ends) and stops its port/play run (port/play/run.py's own SIGTERM
    path); the runner then writes the tables it has and ends, so a stopped
    runner leaves no game stopped and no run going."""
    STOPPING.set()


def append_taps(copy, lines):
    """The tap lines added to the end of the followed copy (the runtime
    reads them within 50 ms, each at its own time)."""
    with open(copy, "a") as f:
        f.write("".join(lines))
        f.flush()


def end_run(proc, wait=120):
    """Ends a port/play run that is still going: its own SIGTERM path, which
    stops link.py and the game and deletes the scratch root; when that does
    not end in WAIT seconds, port/play and everything under it (link.py and
    the game are in a group of their own, which outlives it)."""
    if proc.poll() is not None:
        return
    proc.send_signal(signal.SIGTERM)
    try:
        proc.wait(wait)
    except subprocess.TimeoutExpired:
        below = descendants(proc.pid)
        proc.kill()
        for pid in below:
            try:
                os.kill(pid, signal.SIGKILL)
            except OSError:
                pass
        proc.wait()


def alive(pid):
    """Whether process PID still runs (a dead one its parent has not taken
    yet does not)."""
    try:
        with open("/proc/%d/stat" % pid) as f:
            stat = f.read()
        return stat[stat.rindex(")") + 2:].split()[0] not in ("Z", "X")
    except (OSError, ValueError, IndexError):
        return False


# the guard needs the screens: a game that runs this many seconds with none
# of them readable (no manager in the image, a memory the host does not let
# the runner read) is stopped too
BLIND_AFTER = 20.0


class LinuxProgram:
    """The game of one Linux run, as run_watched reads it: the process whose
    file is the run's IMAGE, its globals at the image's own addresses, its
    seconds from its start, its end through link.py. windows.Program is the
    same for a run of the Windows program (--windows)."""

    def __init__(self, image):
        self.image = image

    def find(self, pid):
        return find_game(pid, self.image)

    def address(self, name):
        return symbol_address(self.image, name)

    def counter(self, folder):
        return counting.linux_counter(self.image, folder)

    def started(self, game):
        return process_start(game)

    def end(self, game):
        end_game(game)

    def stop(self, game):
        """Ends the program at once and without a word, as a machine whose power goes."""
        try:
            os.kill(game, signal.SIGKILL)
        except OSError:
            pass

    def close(self):
        pass


def run_watched(cmd, image, holds=None, guard=True, gate=True, tick=0.01, screens_every=0.1, saves_root=None,
                frame_file=None, taps=None, driver=None, picture=None, times=None):
    """Runs port/play/run.py and, while the game runs, reads it: its
    windows' screens every SCREENS_EVERY seconds and when a button is first
    read, and its gamepads' frames-down counts every TICK seconds.

    The guard (GUARD) stops the run (port/play/run.py's own SIGTERM path,
    which stops link.py and the game and deletes the scratch root) the
    moment a campaign screen opens, or a game start is asked for (the
    session manager's reading, every SCREENS_EVERY seconds: session_start);
    with GUARD "screens" (a script's --game-start) only at a campaign
    screen; and when it cannot read the screens at all (BLIND_AFTER).
    The gate (GATE) stops the game process
    once the game has read a d-pad press twice (the first read moved the
    focus, the second does not, the third would) and lets it go on when the
    script has surely let the button go: HOLDS[button] seconds (the
    script's longest hold of it) after the first read was seen, which is
    after the press came. Seconds count from the game process's start
    (port/play's run seconds within a few hundredths).

    IMAGE is the run's Linux image, or the program to read it by
    (LinuxProgram, windows.Program).

    Returns a dict: status, reads known (whether the button counts could be
    read at all), guard (its stop or None), seen [(second,
    {window: screen id}, {window: dialog id})] at each change, reads (one
    per button press the game read: button, gamepad, second, the most
    frames it counted, the top screen then, the second it was let go, the
    seconds the gate held the game), pauses, saves [(second, count)]
    at each change of the save folders under SAVES_ROOT (count_saves), and
    sessions [(second, manager state, session state, countdown flag)] at
    each change of the session manager's reading, and slots [(second,
    pad 1's profile handle or None, ... pad 4's)] at each change of the
    player slots' reading (read_slots); with FRAME_FILE (the
    run's frame file, --every-frame), frames [[second, number, lit,
    pixels, crc]] for each new frame read (FrameReader).

    TAPS (copy, lines, {copy line: script line}): the tap lines are
    appended to the followed copy once the game process is found (the
    runtime's script starts with the game's input start-up, a moment
    later; it reads the lines either way); the dict's 'taps' gives the
    second and the line map.

    DRIVER (a StepDriver, --ready) is polled with each look and makes the
    steps; PICTURE is the run's frame file, whose newest picture it goes by. The run ends once the driver says so (end_game), and the
    dict's 'ready' and 'ended' say what it did.

    TIMES (a folder for small build files): a frames.Watcher reads the
    program at every frame, and the dict's 'samples' are what it read.

    A game-start script's steps in the game are the runtime's to play (its
    own level mark): the runner reads no level start."""
    holds = holds or {}
    program = LinuxProgram(image) if isinstance(image, str) else image
    tapped = None
    frames = FrameReader(frame_file, time.time()) if frame_file else None
    pictures = FrameReader(picture, time.time()) if driver is not None and picture else None
    last_frames = 0.0
    proc = subprocess.Popen(cmd if driver is None else [sys.executable, "-c", TAKES_INTERRUPT] + cmd, cwd=ROOT,
                            stdout=subprocess.DEVNULL)
    ended = None
    game = mem = base = inp = sess = slot_base = None
    t0 = None
    seen, reads, stop, saves, sessions, slots = [], [], None, [], [], []
    facts, builtins, addrs, last_builtins = [], [], {}, 0.0
    focus, row_at = [], 0.0
    last_saves = 0.0
    current = {}
    paused = None
    closer = 0.0
    last_screens = 0.0
    last_poll = 0.0
    state = None
    sighted, known = 0.0, False
    watcher = None

    def second():
        return round(time.time() - t0, 2)

    def look():
        nonlocal row_at
        got = read_screens(mem, base) if base is not None else None
        if got is not None and (not seen or seen[-1][1] != got[0] or seen[-1][2] != got[1]):
            seen.append((second(), got[0], got[1]))
        row = read_focus(mem, base) if got is not None else None
        if row is not None:
            row_at = second()
        elif second() - row_at > ROW_LOST_AFTER:
            row = [None] * 4
        if row is not None and (not focus or focus[-1][1:] != row):
            focus.append([second()] + row)
        return got

    def resume():
        ev, since = paused
        try:
            os.kill(game, signal.SIGCONT)
        except OSError:
            pass
        ev["paused"] = round(ev.get("paused", 0.0) + time.time() - since, 2)
        ev.setdefault("stops", []).append([round(second() - (time.time() - since), 2), round(second(), 2)])

    try:
        while proc.poll() is None:
            if STOPPING.is_set():
                break
            if paused is not None:
                left = paused[0]["until"] - time.time()
                if left > 0:
                    time.sleep(min(0.05, left))
                    continue
                resume()
                paused = None
            time.sleep(tick)
            if game is None or not os.path.exists("/proc/%d" % game):
                game = program.find(proc.pid)
                if game is None:
                    continue
                if mem is not None:
                    mem.close()
                    mem = None
                try:
                    # (no buffer: a place read twice must be read twice)
                    mem = open("/proc/%d/mem" % game, "rb", buffering=0)
                except OSError:
                    game = None
                    continue
                base = program.address(MANAGER)
                inp = program.address(INPUT)
                sess = program.address(SESSION_MANAGER)
                slot_base = program.address(PLAYER_SLOTS)
                addrs = dict((n, program.address(n)) for n in (
                    MANAGER, SESSION_MANAGER, PLAYER_SLOTS, TIME_GLOBALS, GAME_OPTIONS, TAGS, SAVED_CACHE, FILM))
                t0 = program.started(game) or time.time()
                if times and watcher is None:
                    watcher = counting.Watcher(game, lambda: {
                        "manager": program.address(MANAGER), "frames": program.counter(times),
                        "jobs": (lambda at: at and at + counting.JOBS)(program.address("async_globals"))}, WINDOWS, t0)
                    watcher.start()
                if driver is not None and driver.prober is None:
                    driver.prober = measuring.Probe(
                        lambda text: driver.put({"text": text.rstrip("\n"), "line": None}), program.address,
                        lambda m: sess and read_word(m, sess + MANAGER_SESSION),
                        put=lambda at, data: write_memory(game, at, data), page=lambda: read_page(mem, base),
                        members=lambda: read_members(mem, sess), shared=driver.clock.shared,
                        front=lambda: (driver.top, driver.row) if driver.top is not None else None,
                        clock=(lambda: (read_level(mem, addrs[TIME_GLOBALS]) or (None, None))[1])
                        if addrs.get(TIME_GLOBALS) is not None else None)
                if driver is not None and tapped is None:
                    tapped = {"second": second(), "lines": driver.lines}
                    driver.clock.begin(driver.who, t0)
                if taps and taps[1] and tapped is None:
                    append_taps(taps[0], taps[1])
                    tapped = {"second": second(), "lines": dict((str(k), v) for k, v in taps[2].items())}
            now = time.time()
            if frames is not None and now - last_frames >= FRAMES_EVERY:
                last_frames = now
                frames.poll(second())
            if saves_root and now - last_saves >= SAVES_EVERY:
                last_saves = now
                n = count_saves(saves_root)
                if n is not None and (not saves or saves[-1][1] != n):
                    saves.append((second(), n))
            if base is not None and now - last_screens >= screens_every:
                state = look()
                last_screens = now
                reading = read_session(mem, sess) if sess is not None else None
                if reading is not None and (not sessions or tuple(sessions[-1][1:]) != reading):
                    sessions.append((second(),) + reading)
                held = read_slots(mem, slot_base) if slot_base is not None else None
                if held is not None and (not slots or tuple(slots[-1][1:]) != held):
                    slots.append((second(),) + held)
                if driver is not None and driver.prober is not None:
                    level = read_level(mem, addrs[TIME_GLOBALS]) if addrs.get(TIME_GLOBALS) is not None else None
                    driver.prober.rules.look(mem, level[1] if level and level[0] else None)
                fact = read_facts(mem, addrs)
                if not facts or facts_key(facts[-1][1]) != facts_key(fact):
                    facts.append((second(), fact))
                if now - last_builtins >= BUILTINS_EVERY:
                    # each tick until the first read with variants, then every few seconds
                    got = read_builtins(mem, addrs)
                    if got:
                        last_builtins = now
                        if not builtins or builtins[-1][1] != got:
                            builtins.append((second(), got))
                if state is not None and guard:
                    hit = sorted(s for s in state[0].values() if s in GUARD_SCREENS)
                    words = session_start(reading) if guard != "screens" else None
                    if hit:
                        stop = {"second": second(), "screen": hit[0], "what": GUARD_SCREENS[hit[0]]}
                    elif words:
                        stop = {"second": second(), "screen": top_screen(state[0]), "what": "a game start",
                                "text": words}
                    if stop:
                        break
            elif base is not None and now < closer:
                state = look() or state
            if state is not None:
                sighted = now
            elif guard and now - max(sighted, t0) > BLIND_AFTER and alive(game):
                stop = {"second": second(), "screen": None, "what": "blind",
                        "text": "it could not read the game's screens for %g s" % BLIND_AFTER}
                break
            if driver is not None and driver.prober is not None and driver.prober.active:
                level = read_level(mem, addrs[TIME_GLOBALS]) if addrs.get(TIME_GLOBALS) is not None else None
                driver.prober.look(mem, level[1] if level and level[0] else None, time.time() - t0)
            if driver is not None and state is not None and ended is None:
                now = time.time()
                top = top_screen(state[0])
                level = read_level(mem, addrs[TIME_GLOBALS]) if addrs.get(TIME_GLOBALS) is not None else None
                driver.see(now, top, focus[-1][3:5] if focus and focus[-1][2] == top and top is not None else None,
                           level[1] if level and level[0] else None)
                if pictures is not None:
                    pictures.poll(second())
                newest = pictures.frames[-1] if pictures is not None and pictures.frames else None
                driver.film = showing.read_film(mem, addrs.get(FILM))
                driver.poll(now, now - t0, newest and (newest[1], newest[2] * BLACK_PART < newest[3]))
                why = driver.over(now)
                if why:
                    ended = {"second": second(), "why": why, "whole": driver.stopped or not driver.clock.failed,
                             "stopped": driver.stopped}
                    (program.stop if driver.stopped else program.end)(game)
            counts = read_counts(mem, inp) if inp is not None else None
            if counts is None:
                continue
            known = True
            polled, last_poll = last_poll, second()
            for key, n in sorted(counts.items()):
                ev = current.get(key)
                if n and ev is None:
                    got = look()
                    state = got or state
                    ev = {"button": key[1], "gamepad": key[0], "second": second(), "most": n,
                          "top": top_screen(state[0]) if state else None, "wall": time.time(),
                          "before": polled}
                    current[key] = ev
                    reads.append(ev)
                    if key[1] in DPAD:
                        closer = time.time() + CLOSER_LOOKS
                elif n and ev is not None:
                    ev["most"] = max(ev["most"], n)
                elif not n and ev is not None:
                    ev["up"] = second()
                    del current[key]
                    continue
                if gate and ev is not None and key[1] in DPAD and n >= 2 and "until" not in ev:
                    until = ev["wall"] + holds.get(key[1], 8.0) + GATE_MARGIN
                    ev["until"] = until
                    if until > time.time():
                        try:
                            os.kill(game, signal.SIGSTOP)
                            paused = (ev, time.time())
                        except OSError:
                            pass
                        break
    finally:
        # every way out: the run's own end, the guard, a stop from outside,
        # and an error of the runner's own, which must not leave a game
        # running with no guard
        if paused is not None:
            resume()
        if mem is not None:
            mem.close()
        if watcher is not None:
            watcher.stop()
        if driver is not None:
            driver.clock.leave(driver.who, time.time())
        end_run(proc)
        program.close()
    for ev in reads:
        ev.pop("wall", None)
        ev.pop("until", None)
    return {"status": proc.returncode, "guard": stop, "seen": seen, "reads": reads, "reads known": known,
            "saves": saves,
            "sessions": sessions, "slots": slots, "paused": round(sum(ev.get("paused", 0.0) for ev in reads), 1),
            "frames": frames.frames if frames is not None else None, "taps": tapped,
            "pictures": [f[:2] for f in pictures.frames] if pictures is not None else None,
            "samples": watcher.samples if watcher is not None else None,
            "focus": focus, "facts": [[at, f] for at, f in facts], "builtins": [[at, b] for at, b in builtins],
            "ended": ended, "settings": None if driver is None or driver.prober is None else driver.prober.results,
            "ready": None if driver is None else {
                "made": driver.made, "failed": driver.failed, "most": driver.most, "moves": driver.moves,
                "finds": driver.finds,
                "films": driver.films.played}}


# ---------------------------------------------------------------- the runs

def saves_folder(own, program="", out=None):
    """The folder of a script's kept saves (its settings OWN), or None, with
    the tables in OUT; each PROGRAM keeps its own, so that both can play the
    paths at once."""
    name = (own.get("--saves") or own.get("--saves-new") or own.get("--saves-given") or [None])[-1]
    harm = "-" + own["--saves-harm"][-1] if "--saves-harm" in own else "-given" if "--saves-given" in own else ""
    return name and os.path.join(out or MENUS_OUT, SAVES, name + harm + program)


def given_saves(own, out=None):
    """The folder of the saves a script's --saves-given names, or None while nobody has laid any there."""
    folder = saves_folder({"--saves": own["--saves-given"]}, "", out)
    return folder if os.path.isdir(os.path.join(folder, SAVES_DRIVES[0])) and keeping.saves_in(folder) else None


def ready_saves(own, folder, program="", out=None):
    """The folder of a script's kept saves as its run finds it: empty for
    --saves-new, a damaged copy for --saves-harm, a copy as it was laid
    there for --saves-given, else as it was left."""
    if "--saves-given" in own:
        source = given_saves(own, out)
        if source is None:
            raise SystemExit("menus/run.py: no saves in %s: copy the u and t folders of kept saves there (port/play's "
                             "--keep-saves makes them)" % saves_folder({"--saves": own["--saves-given"]}, "", out))
        shutil.rmtree(folder, ignore_errors=True)
        shutil.copytree(source, folder)
    if "--saves-new" in own or "--saves-harm" in own:
        shutil.rmtree(folder, ignore_errors=True)
    if "--saves-harm" in own:
        source = saves_folder({"--saves": own["--saves"]}, program, out)
        if not keeping.saves_in(source):
            raise SystemExit("menus/run.py: no saves to damage in %s: play the path that makes them first" % source)
        keeping.harm(source, folder, own["--saves-harm"][-1])
    for letter in SAVES_DRIVES:
        os.makedirs(os.path.join(folder, letter), exist_ok=True)


def saves_env(folder, named=os.path.abspath):
    """The settings that put the saves' drives in FOLDER, NAMED as the
    program names a host path."""
    return ["HALO2_PORT_DRIVE_%s=%s" % (letter.upper(), named(os.path.join(folder, letter))) for letter in SAVES_DRIVES]


def play_command(args, path, name, own, gated=False, follow=False, play=None):
    """port/play/run.py's command for a script. A gated run leaves link.py's
    sampler off (it stops and resumes the game every few seconds, which
    would end the gate's stops early): the runner reads the screens itself."""
    seconds = float(own.get("--seconds", [args.seconds or DEFAULTS["seconds"]])[-1])
    tag = own.get("--tag", [args.tag or DEFAULTS["tag"]])[-1]
    sample = own.get("--sample", [args.sample or DEFAULTS["sample"]])[-1]
    every = own.get("--every", [args.every or DEFAULTS["every"]])[-1]
    if getattr(args, "windows", False):
        return windows_command(args, path, name, own, seconds, tag, every, play)
    cmd = [sys.executable, args.play, "--script", path, "--name", "menus-" + name, "--tag", tag,
           "--seconds", "%g" % seconds, "--no-trace", "--every", str(every)]
    if gated:
        sample = None
    else:
        cmd += ["--sample", str(sample)]
        for spec in watch_specs():
            cmd += ["--watch", spec]
    if args.look:
        cmd.append("--png")
    for opt in ("--graphics", "--port-opt", "--online-loopback", "--cache"):
        if opt in own:
            cmd += [opt, own[opt][-1]]
    plan = None
    if "--cache" in own:
        # the kept cache's preferences (PREFERENCES): port/play's own option
        # when the harness called has it
        mode = own.get("--preferences", [getattr(args, "preferences", None) or PREFERENCES[0]])[-1]
        option, by_runner, problem = preferences_plan(mode, play, args.play)
        if option:
            cmd.append(option)
        plan = {"mode": mode, "option": option, "runner": by_runner, "problem": problem}
    for opt in ("--env", "--link-arg"):
        for v in own.get(opt, []):
            cmd.append("%s=%s" % (opt, v))
    if getattr(args, "every_frame", False):
        for v in EVERY_FRAME_ENV:
            cmd.append("--env=%s" % v)
    saves = saves_folder(own, out=args.menus_out)
    if saves:
        cmd += ["--env=%s" % v for v in saves_env(saves)]
    if follow:
        cmd.append("--env=%s" % FOLLOW_ENV)
    if getattr(args, "draw_frames", None):
        cmd.append("--env=%s" % draw_frames_env(args.draw_frames))
    if getattr(args, "times", False):
        cmd.append("--env=%s=%s" % (PARTS_ENV, os.path.abspath(os.path.join(args.menus_out, name + PARTS_KEPT))))
    if args.data:
        cmd += ["--data", args.data]
    for v in args.play_arg:
        cmd.append(v)
    if args.out:
        cmd += ["--out", args.out]
    settings = {"seconds": seconds, "tag": tag, "sample": sample, "every": every, "gate": gated, "saves": saves,
                "every frame": bool(getattr(args, "every_frame", False)),
                "own": dict((k, v) for k, v in own.items())}
    if plan:
        settings["preferences plan"] = plan
    if GAME_START in own:
        # whether port/play gets the player's executable (never its name)
        settings["game start"] = {"executable": bool(os.environ.get("HALO2_PORT_XBE"))}
    return cmd, settings


def windows_command(args, path, name, own, seconds, tag, every, play):
    """The same path's run on the Windows program (--windows): port/winplay's
    command and the settings for the table, as play_command gives them."""
    bases = play.online_loopback(own["--online-loopback"][-1]) if "--online-loopback" in own else []
    saves = saves_folder(own, "-windows", args.menus_out)
    settings = {"seconds": seconds, "every": every, "gate": True, "windows": True, "sample": None, "saves": saves,
                "tag": tag if args.tags else windows.TAG_NATIVE if bases else windows.TAG,
                "every frame": False, "own": dict((k, v) for k, v in own.items())}
    env = list(own.get("--env", [])) + (saves_env(saves, windows.wine_path) if saves else []) + [FOLLOW_ENV]
    if args.draw_frames:
        env.append(draw_frames_env(args.draw_frames))
    if args.times:
        env.append("%s=%s" % (PARTS_ENV, windows.wine_path(os.path.join(args.menus_out, name + PARTS_KEPT))))
    folder = None
    if "--cache" in own:
        folder = os.path.join(args.out or PLAY_OUT, "cache", own["--cache"][-1])
        settings["cache folder"] = folder
        settings["preferences"] = own.get("--preferences", [args.preferences or PREFERENCES[0]])[-1]
    cmd = windows.play_command(play, path, name, dict(settings, bases=bases), env, folder, args.data, args.look,
                               args.winplay_out, args.port_out, args.winplay)
    if GAME_START in own:
        settings["game start"] = {"executable": bool(os.environ.get("HALO2_PORT_XBE"))}
    return cmd, settings


def draw_frames_env(what):
    """--draw-frames' setting for the run: WHAT is a whole number N (one
    frame in N is drawn) or a number with an s after it (one every so many
    seconds), as port/graphics reads it; None for anything else. More than
    DRAW_FRAMES_MOST seconds between two drawn frames would leave a press
    with no picture of its own screen."""
    m = re.match(r"^(\d+)$|^(\d+(?:\.\d+)?)s$", what or "")
    if not m or (m.group(1) and not 1 <= int(m.group(1)) <= 1000) or \
            (m.group(2) and not 0 < float(m.group(2)) <= DRAW_FRAMES_MOST):
        return None
    return "%s=%s" % (DRAW_FRAMES, what)


def dpad_holds(steps):
    """{d-pad button: the longest hold the script gives it}."""
    holds = {}
    for s in steps:
        if s["action"] == "press" and s["words"] and s["words"][0] in DPAD:
            hold = float(s["words"][1]) if len(s["words"]) > 1 else 0.5
            holds[s["words"][0]] = max(hold, holds.get(s["words"][0], 0.0))
    return holds


def newest_progress(play_out, count=3):
    """The newest menu runs' progress tables (for --dpad-hold auto)."""
    found = glob.glob(os.path.join(play_out, "menus-*", "progress.tsv"))
    found.sort(key=os.path.getmtime, reverse=True)
    return found[:count]


def run_stops(progress, menus_out):
    """The gate's stops in the run whose progress table is PROGRESS, from
    its path's table (none without one)."""
    name = os.path.basename(os.path.dirname(progress))[len("menus-"):]
    try:
        with open(os.path.join(menus_out, name + ".json")) as f:
            return gate_stops(json.load(f).get("reads"))
    except (OSError, ValueError):
        return []


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("scripts", nargs="*", help="script names in port/menus/scripts (default: every one)")
    ap.add_argument("--seconds", type=float, help="each run's time limit when its script gives none (300)")
    ap.add_argument("--tag", help="link.py's tag when the script gives none (menus)")
    ap.add_argument("--sample", type=float, help="link.py's sample interval in seconds (2; ungated runs only)")
    ap.add_argument("--every", type=float, help="keep the newest frame every SECONDS (3)")
    ap.add_argument("--data", help="the data folder (default: port/play/run.py's, $HALO2_PORT_DRIVE_D)")
    ap.add_argument("--look", action="store_true", help="keep each run's frames with PNG copies to look at")
    ap.add_argument("--every-frame", action="store_true", help="have the graphics device write every frame on its "
                    "presenting thread and read each one's numbers while the run goes (pixels lit, the 3D "
                    "backdrop by frame number; no picture kept)")
    ap.add_argument("--play-arg", action="append", default=[], help="any other port/play/run.py option")
    ap.add_argument("--no-guard", action="store_true", help="no guard (it stops a run when a campaign screen "
                                                            "opens)")
    ap.add_argument("--no-gate", action="store_true", help="no gate: a d-pad press moves once only while a frame "
                    "takes half its hold to its hold (needs --dpad-hold); link.py's sampler reads the screens")
    ap.add_argument("--dpad-hold", help="play a copy of each script (under build/menus/scripts/) with every d-pad "
                    "press held SECONDS, or 'auto': scaled from the newest menu runs' frame time (README)")
    ap.add_argument("--slack", type=float, help="play copies of the game-start scripts (under build/menus/scripts/) "
                    "that wait SECONDS more after each game's start and for its end, in every script of a group "
                    "alike: for a machine so loaded that either takes a minute or more (README)")
    ap.add_argument("--pace", type=float, help="play copies of the scripts (under build/menus/scripts/) with every "
                    "wait times FACTOR (%g to 1), for a game that keeps its own pace: with --draw-frames (README)"
                    % PACE_LEAST)
    ap.add_argument("--ready", type=float, metavar="SECONDS", help="make each step from here, a press once the screen "
                    "and row its comment names are up (waiting up to SECONDS, %g to %g) and as a tap, the copies of a "
                    "game on one clock that stands still meanwhile, and end the run after the last step: for a "
                    "machine so loaded that presses come too early (README)" % (READY_LEAST, READY_MOST))
    ap.add_argument("--draw-frames", metavar="N|SECONDSs", help="have the graphics device draw one frame in N, or one "
                    "every so many seconds (1s): the game plays every frame, and a loaded machine keeps its pace")
    ap.add_argument("--times", action="store_true", help="count the frames from each press to its finished screen, and "
                    "say what they and their processor time went on (needs --ready; frames.py)")
    ap.add_argument("--spread", help="with --parallel: share the scripts that give no link tag of their own "
                    "among these tags (comma-separated, e.g. menus,menus-b), one thread each")
    ap.add_argument("--parallel", action="store_true", help="play the scripts of each link tag in a thread of "
                    "their own (two tags: two runs at once)")
    ap.add_argument("--preferences", choices=PREFERENCES, help="what a run that keeps a cache (--cache) does "
                    "with the game's kept preferences file when its script does not say: 'reset' (deleted before "
                    "the run, port/play's --forget-preferences: the lobby opens on the game's defaults and the maps "
                    "are copied again; the default), 'frozen' (port/play's --freeze-preferences: every run begins "
                    "from the file an earlier run left and the map copies stay) or 'kept' (left as it is)")
    ap.add_argument("--windows", action="store_true", help="play the paths on the port's Windows program under Wine, "
                    "through port/winplay, in place of the Linux one (needs --ready; its tables go to "
                    "build/menus/windows)")
    ap.add_argument("--relink", action="store_true", help="with --windows: link the images these paths need again, "
                    "from the files as they are now, and end (a Linux run always does; a Windows run takes the "
                    "image that is there)")
    ap.add_argument("--tags", metavar="TAG[,TAG...]", help="the link tag of each script in the order given, in place "
                    "of its own (port/menus/set.py's places)")
    ap.add_argument("--caches", metavar="NAME[,NAME...]", help="the kept cache of each script in the order given, in "
                    "place of its own; a script that keeps none has none")
    ap.add_argument("--pictures", metavar="FOLDER", help="keep one picture of each screen a path's presses found, in "
                    "FOLDER, as PATH-LINE-SCREEN.bmp (delete them by hand; port/menus/pictures.py compares two "
                    "folders)")
    ap.add_argument("--check", action="store_true", help="check the scripts' format only")
    ap.add_argument("--dry-run", action="store_true", help="print each run's command; no run")
    ap.add_argument("--table-only", action="store_true", help="write the tables again from the last runs")
    ap.add_argument("--clean", action="store_true", help="delete the menu runs' frames and scratch roots")
    ap.add_argument("--play", default=PLAY_RUN, help=argparse.SUPPRESS)
    # the port/play run.py whose script reader reads the scripts (default:
    # --play when it is a run.py, else this tree's)
    ap.add_argument("--reader", default=None, help=argparse.SUPPRESS)
    # the runtime's gamepad script source (whether it reads the pad word)
    ap.add_argument("--runtime", default=RUNTIME_SCRIPT, help=argparse.SUPPRESS)
    ap.add_argument("--out", default=None, help=argparse.SUPPRESS)
    ap.add_argument("--menus-out", default=None, help=argparse.SUPPRESS)
    ap.add_argument("--winplay", default=windows.WINPLAY_RUN, help=argparse.SUPPRESS)
    ap.add_argument("--winplay-out", default=windows.WINPLAY_OUT, help=argparse.SUPPRESS)
    ap.add_argument("--port-out", default=os.path.join(ROOT, "build", "port"), help=argparse.SUPPRESS)
    ap.add_argument("--src", default=SRC, help=argparse.SUPPRESS)
    args = ap.parse_args(argv)
    if args.menus_out is None:
        args.menus_out = os.path.join(MENUS_OUT, "windows") if args.windows else MENUS_OUT
    if args.windows and args.ready is None and not (args.dry_run or args.table_only or args.check or args.clean):
        print("menus/run.py: --windows needs --ready SECONDS: the runner makes the steps itself, by the game's own "
              "screens")
        return 1
    if args.pictures and args.ready is None:
        print("menus/run.py: --pictures needs --ready SECONDS: each press waits for its screen's picture")
        return 1
    if args.times and (args.ready is None or args.draw_frames):
        print("menus/run.py: --times needs --ready SECONDS and every frame drawn (no --draw-frames)")
        return 1
    if args.windows and (args.no_gate or args.every_frame or args.play_arg):
        print("menus/run.py: --windows takes no --no-gate, --every-frame or --play-arg (they are port/play's)")
        return 1

    play = load_play_run(args.reader or (args.play if os.path.basename(args.play) == "run.py" else PLAY_RUN))
    play_out = args.out or PLAY_OUT
    gated = not args.no_gate
    if args.clean:
        cmd = [sys.executable, args.play, "--clean"] + (["--out", args.out] if args.out else [])
        return subprocess.call(cmd, cwd=ROOT)
    paths = script_paths(args.scripts)
    bad = 0
    checked = []
    for path in paths:
        steps, problems = check_script(play, path)
        for line, why in problems:
            print("menus/run.py: %s: line %d: %s" % (os.path.relpath(path, ROOT), line, why))
        bad += len(problems)
        checked.append((path, steps))
    if bad:
        return 1
    hold = None
    if args.dpad_hold == "auto":
        newest = newest_progress(play_out)
        measured = measured_frame_time(newest, stops=dict((p, run_stops(p, args.menus_out)) for p in newest))
        hold = auto_dpad_hold(measured, gated)
        print("menus/run.py: --dpad-hold auto: %g s (%s)" % (hold, "the menus' frame time: median %.2f s, slowest "
              "%.2f s over %d frames" % (measured["median"], measured["slowest"], measured["frames"])
              if measured else "no menu run measured yet"))
    elif args.dpad_hold is not None:
        try:
            hold = float(args.dpad_hold)
        except ValueError:
            hold = -1
        if not 0 < hold <= 8:
            print("menus/run.py: --dpad-hold takes 'auto' or 0 to 8 seconds (the scripts' d-pad presses come 12 s "
                  "apart)")
            return 1
    if hold is not None:
        held = []
        for path, _ in checked:
            copy = dpad_hold_copy(path, hold, os.path.join(args.menus_out, "scripts"))
            held.append((copy, check_script(play, copy)[0]))
        checked = held
    if args.slack is not None:
        if not 0 < args.slack <= 600:
            print("menus/run.py: --slack takes more than 0 and up to 600 seconds")
            return 1
        slacked = slack_copies(play, [p for p, _ in checked], args.slack, os.path.join(args.menus_out, "scripts"))
        checked = [(slacked[p], check_script(play, slacked[p])[0]) if p in slacked else (p, s) for p, s in checked]
    if args.draw_frames is not None and draw_frames_env(args.draw_frames) is None:
        print("menus/run.py: --draw-frames takes one frame in N (1 to 1000) or a number of seconds with an s after it "
              "(up to %gs)" % DRAW_FRAMES_MOST)
        return 1
    ready = {}
    if args.ready is not None:
        if not READY_LEAST <= args.ready <= READY_MOST:
            print("menus/run.py: --ready takes %g to %g seconds" % (READY_LEAST, READY_MOST))
            return 1
        for path, _ in checked:
            for line, why in ready_steps(play, path)[1]:
                print("menus/run.py: %s: line %d: %s" % (os.path.basename(path), line, why))
                return 1
        for group in slack_groups([p for p, _ in checked], every=True):
            if len(group) > 1 and not args.parallel and not args.dry_run and not args.table_only and not args.check:
                print("menus/run.py: --ready waits for every copy of a game: play %s with --parallel" % ", ".join(
                    os.path.basename(p) for p in group))
                return 1
            clock = ReadyClock(len(group))
            for path, times in zip(group, ready_times(play, group, args.pace or 1.0)):
                ready[os.path.basename(path)] = (clock, times)
    if args.pace is not None:
        if not PACE_LEAST <= args.pace <= 1:
            print("menus/run.py: --pace takes %g to 1" % PACE_LEAST)
            return 1
        paced = [pace_copy(p, args.pace, os.path.join(args.menus_out, "scripts"), bool(args.ready)) for p, _ in checked]
        checked = [(p, check_script(play, p)[0]) for p in paced]
    if not gated and hold is None:
        long_holds =[(p, b, h) for p, s in checked for b, h in dpad_holds(s).items() if h > 2]
        if long_holds:
            p, b, h = long_holds[0]
            print("menus/run.py: --no-gate: %s holds %s %g s, which moves the focus on every frame after the "
                  "second; give --dpad-hold (one and a half menu frames, or 'auto')" % (os.path.basename(p), b, h))
            return 1
    if args.check:
        print("menus/run.py: %d scripts read with no problem" % len(paths))
        return 0
    padded = [os.path.basename(p) for p, s in checked if any(x.get("pad", 1) != 1 for x in s)]
    if padded and not args.dry_run and not args.table_only and runtime_knows_pad(args.runtime) is False:
        print("menus/run.py: %s give steps to another gamepad (pad N), which this tree's runtime does not read "
              "(port/runtime/gamepad_script.c); run them from a tree that has it "
              "(port/menus/README.md, 'A second player')" % ", ".join(padded))
        return 1
    # (a dry run names no screen, and the source takes a while to read)
    names = {} if args.dry_run else screen_names(args.src)
    if args.windows and not (args.dry_run or args.table_only):
        for native in sorted(set("--online-loopback" in script_settings(p)[0] for p, _ in checked)):
            problem = windows.build(native, args.port_out, args.relink)
            if problem:
                print("menus/run.py: %s" % problem)
                return 1
    if args.windows and args.relink:
        return 0
    results = []
    lock = threading.Lock()
    if threading.current_thread() is threading.main_thread():
        signal.signal(signal.SIGTERM, stop_on_term)

    def say(text):
        with lock:
            print(text, end="" if text.endswith("\n") else "\n", flush=True)

    spread = [t for t in (args.spread or "").split(",") if t]
    if spread and not args.parallel:
        print("menus/run.py: --spread needs --parallel")
        return 1
    if spread and any(not re.match(r"^[A-Za-z0-9_.-]+$", t) for t in spread):
        print("menus/run.py: --spread takes link tags (letters, digits, '-', '_', '.')")
        return 1
    given = {}                      # path -> its own settings changed by --tags and --caches
    for option, values in (("--tag", args.tags), ("--cache", args.caches)):
        values = [v for v in (values or "").split(",") if v]
        if not values:
            continue
        if len(values) != len(checked) or any(not re.match(r"^[A-Za-z0-9_-]+$", v) for v in values):
            print("menus/run.py: %ss takes a name for each script (letters, digits, '-', '_'): %d for %d" % (
                option, len(values), len(checked)))
            return 1
        for (path, _), v in zip(checked, values):
            if option == "--tag" or option in script_settings(path)[0]:
                given.setdefault(path, {})[option] = [v]
    # with --spread, each script that gives no tag of its own gets one of the
    # listed tags in turn (in the order the scripts come)
    spread_tags = {}
    for i, (path, _) in enumerate(p for p in checked if "--tag" not in script_settings(p[0])[0]):
        if spread:
            spread_tags[path] = spread[i % len(spread)]

    def run_path(path, steps):
        """One script's run and table: its table's data, or None when it
        did not run."""
        name = os.path.splitext(os.path.basename(path))[0]
        own, _ = script_settings(path)
        if path in spread_tags:
            own = dict(own, **{"--tag": [spread_tags[path]]})
        own = dict(own, **given.get(path, {}))
        write = not (args.dry_run or args.table_only)
        copy, tap_lines, line_map = play_copy(path, play, os.path.join(args.menus_out, "run-scripts"), write=write)
        clock = driver = None
        if ready:
            clock, times = ready[os.path.basename(path)]
            tap_lines = []
            copy, lines = ready_copy(path, os.path.join(args.menus_out, "run-scripts"), write=write)
        level_mark = None
        if GAME_START in own:
            # the runtime makes the script's level mark; a tree
            # whose runtime counts no level between two looks would never
            # make it at a game's start from a lobby
            level_mark = "runtime"
            if runtime_counts_levels(args.runtime) is False and not (args.dry_run or args.table_only):
                say("menus/run.py: %s starts a game, and this tree's runtime does not count a level whose start "
                    "falls between two of its looks (port/runtime/gamepad_script.c), so "
                    "its level mark would not be made; run it from a tree that has it" % os.path.basename(path))
                return None
        if clock:
            own = dict(own, **{"--seconds": ["%g" % (float(own.get("--seconds", [
                args.seconds or DEFAULTS["seconds"]])[-1]) + READY_ROOM)]})
        cmd, settings = play_command(args, copy, name, own, gated, follow=bool(tap_lines or clock), play=play)
        ends = own.get("--ends", [ENDS])[-1]
        settings["ends"] = ends if ends in ("any", ENDS) or ends.startswith(ENDS_DASHBOARD) else int(ends, 0)
        if clock:
            settings["ready"] = args.ready
            driver = StepDriver(name, ready_steps(play, path)[0], times, clock, lines,
                                lambda line: append_taps(copy, [line]), args.ready, settings["ends"],
                                bool(args.pictures))
        plan = settings.pop("preferences plan", None)
        if driver:
            driver.kept = (plan["mode"] if plan else settings.get("preferences")) in ("frozen", "kept")
        if plan and plan["problem"]:
            say("menus/run.py: %s: %s" % (name, plan["problem"]))
            return None
        if level_mark:
            settings["level mark"] = level_mark
            if args.slack is not None:
                settings["slack"] = args.slack
        if args.pace is not None:
            settings["pace"] = args.pace
        if args.times:
            settings["times"] = True
        if args.draw_frames is not None:
            settings["draw frames"] = args.draw_frames
        if tap_lines:
            settings["taps"] = len(tap_lines)
        if args.dry_run:
            say(" ".join(shlex.quote(c) for c in cmd))
            return None
        run_dir = os.path.join(args.winplay_out if args.windows else play_out, "menus-" + name)
        since, watched = None, {}
        if args.table_only:
            table = kept_table(os.path.join(args.menus_out, name + ".json"))
            watched = kept_readings(table)
            # what only the run knew (whether port/play had the executable,
            # what became of the kept preferences) comes from its table
            ran = table.get("settings") or {}
            for key in ("game start", "preferences", "level mark", "slack", "pace", "draw frames", "ready", "times"):
                if key in ran:
                    settings[key] = ran[key]
        else:
            if plan and plan["runner"]:
                settings["preferences"] = reset_preferences(play_out, own["--cache"][-1], play)
            elif plan:
                settings["preferences"] = plan["mode"]
            say("menus/run.py: %s: %s" % (name, " ".join(shlex.quote(c) for c in cmd)))
            since = time.time()
            if settings["saves"]:
                ready_saves(own, settings["saves"], "-windows" if args.windows else "", args.menus_out)
            image = os.path.join(args.port_out, settings["tag"], "image-run.elf")
            guard_mode = False if args.no_guard or CAMPAIGN in own else "screens" if GAME_START in own else True
            picture, held = os.path.join(args.port_out, settings["tag"], "run", "frame.bmp"), None
            if args.windows:
                program = windows.Program(settings["tag"], name, args.winplay_out, args.port_out)
                picture = program.frame_file
                if "cache folder" in settings:
                    held = windows.Cache(play, settings["cache folder"], settings["preferences"])
                    settings["preferences"] = held.did
            try:
                watched = run_watched(cmd, program if args.windows else image, dpad_holds(steps), guard=guard_mode,
                                      gate=gated, saves_root=settings["saves"] or os.path.join(run_dir, "root"),
                                      frame_file=picture if args.every_frame else None,
                                      taps=(copy, tap_lines, line_map) if tap_lines else None, driver=driver,
                                      picture=picture, times=os.path.join(args.menus_out, "offsets")
                                      if args.times else None)
            finally:
                if held:
                    held.close()
            if tap_lines and not watched.get("taps"):
                say("menus/run.py: %s: the game never ran, so its %d taps were not appended" % (
                    name, len(tap_lines)))
            if settings["saves"]:
                measuring.keep(os.path.join(settings["saves"], measuring.KEPT_FILE), watched.get("settings"),
                               "--saves-new" in own)
            status = watched["status"]
            guard = watched.get("guard")
            if guard:
                say("menus/run.py: %s: the guard stopped the run at %.1f s: %s" % (
                    name, guard["second"], guard_words(guard)))
            elif status:
                say("menus/run.py: %s: port/play/run.py ended with status %d" % (name, status))
        if plan and plan["option"] and not args.table_only:
            # port/play's own words for what it did (its report's settings)
            settings["preferences"] = "%s (port/play's %s: %s)" % (
                plan["mode"], plan["option"], play_preferences(run_dir, since) or "no word in its report")
        if not fresh(os.path.join(run_dir, "report.json"), since) and not watched.get("guard"):
            if args.table_only and not watched["seen"] and not watched.get("reads"):
                say("menus/run.py: %s: no run to write a table from" % name)
                return None
            # (a run that left nothing gets a table too: an older run's must
            # not stand for it)
            say("menus/run.py: %s: no run report; the table is the runner's own readings" % name)
        data, text = write_table(name, run_dir, args.menus_out, steps, settings, names, since, watched)
        say(text)
        if args.pictures and not args.table_only:
            say("menus/run.py: %s: %d pictures kept in %s" % (name, keep_pictures(data, run_dir, args.pictures),
                                                             args.pictures))
        if not args.look and os.path.isdir(os.path.join(run_dir, "frames")):
            shutil.rmtree(os.path.join(run_dir, "frames"))
        return data

    def run_paths(group):
        for path, steps in group:
            if STOPPING.is_set():
                say("menus/run.py: %s: not run (the runner was asked to stop)" % os.path.basename(path))
                continue
            try:
                data = run_path(path, steps)
            except Exception:
                # one path's failure stops no other path, in either way of
                # playing them (a thread's would go unnoticed)
                say("menus/run.py: %s: the runner failed:\n%s" % (os.path.basename(path), traceback.format_exc()))
                data = None
            if os.path.basename(path) in ready:
                # (a copy that never ran, too: the others of its game end)
                ready[os.path.basename(path)][0].leave(os.path.splitext(os.path.basename(path))[0], time.time())
            if data is not None:
                with lock:
                    results.append(data)

    if args.parallel and not args.dry_run and not args.table_only:
        # one thread per link tag: runs with two tags never share a build
        groups = {}
        for path, steps in checked:
            own, _ = script_settings(path)
            tag = spread_tags.get(path) or dict(own, **given.get(path, {})).get(
                "--tag", [args.tag or DEFAULTS["tag"]])[-1]
            groups.setdefault(tag, []).append((path, steps))
        threads = [threading.Thread(target=run_paths, args=(g,)) for _, g in sorted(groups.items())]
        for t in threads:
            t.start()
        for t in threads:
            t.join()
    else:
        run_paths(checked)
    if args.dry_run:
        return 0
    # the summary is every table in the folder, those of earlier runs too, so
    # two runners at once leave one that has both
    tables = [kept_table(p) for p in sorted(glob.glob(os.path.join(args.menus_out, "*.json")))]
    text = summary_text([d for d in tables if "presses" in d and "name" in d])
    if results:
        write_whole(os.path.join(args.menus_out, "summary.txt"), text)
        print(text, end="")
    good = sum(1 for d in results if not d["wrong"])
    print("menus/run.py: this time %d of %d paths went as their scripts are written" % (good, len(checked)))
    return 0 if good == len(checked) else 1


if __name__ == "__main__":
    sys.exit(main())
