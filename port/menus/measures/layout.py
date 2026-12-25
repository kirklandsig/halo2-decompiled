"""Where the running game keeps what the measurements read, by the names and offsets of its own source."""
from runner.gamepads import BUTTONS

PROBE_MOST = 600.0          # seconds a measurement may take before the step is made without it
WALK_MOST = 900.0           # and one that takes something across a map nobody of the run has walked yet
GAMEPAD_PREFERENCES = "g_input_gamepad_globals"
CONTROL, PLAYERS = "g_player_control_globals", "g_player_records"
OBJECTS, VOICE, VOICE_ENGINE = "g_object_headers", "g_voice_globals", "g_voice_xhv"
LANGUAGE, MAP_GLOBALS, SCENARIO = "g_game_language", "g_globals_tag", "g_scenario"
ENGINE = "g_multiplayer_match_state"
# a player slot (s_player_slot_view) and the profile in it (s_player_profile_settings), offsets in the slot
PROFILE, PROFILE_SIZE = 0x18, 0x1e0
LOOKS_AT, LOOKS_SIZE = 0x118, 8                         # four colours, model, two emblem parts, emblem flag
# the gamepad preferences (s_gamepad_preferences) and the mapped input after the four of them (s_mapped_gamepad_state)
PREFERENCES_SIZE, MAPPED, MAPPED_SIZE = 0x1c, 0x70, 0x50
# the player control globals (s_player_control_globals_view): an entry a local player
CONTROL_FIRST, CONTROL_SIZE = 0x14, 0x94
CONTROL_UNIT, CONTROL_ANGLES, CONTROL_LEVELS = 0x0, 0x10, 0x30
PLAYER_LOOKS = 0x84
PLAYER_SIZE, PLAYER_UNIT, PLAYERS_MOST = 0x21c, 0x2c, 16    # s_player_datum
POOL_COUNT, HEADER_SIZE = 0x20, 0xc                     # the objects' pool: its places and an object's header
UNIT_LIFE, UNIT_WEAPONS, UNIT_GRENADES = 0xec, 0x218, 0x23e     # body and shield; four weapons; two kinds of grenade
MAP_LANGUAGE = 0xac
RULES_TAG, RULES_DATA, RULES_OBJECTS = 0x16c, 0xc, 0x74
TRIED = BUTTONS[:8] + BUTTONS[14:]
# input_apply_layouts's switch: what (left x, left y, right x, right y) drive for each stick layout
AXES = (("side", "ahead", "turn", "look"), ("turn", "look", "side", "ahead"),
        ("turn", "ahead", "side", "look"), ("side", "look", "turn", "ahead"))
TICKS = 30.0                                            # the game's ticks a second
# the campaign's kept state (s_game_state_globals, include/game_state_memory.h) and the difficulty in the game options
STORE, STORE_SAVED, STORE_TIME, DIFFICULTY, MAP_NAME = "g_allocator_storage", 0x2, 0x2518, 0x132, 0x24
