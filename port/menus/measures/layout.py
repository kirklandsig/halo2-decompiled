"""Give the names and offsets the measurements use to read the running game.
These come from the game's own source.
Also define the time limits, the buttons to test and what each stick axis controls."""
from runner.gamepads import BUTTONS

PROBE_MOST = 600.0          # time budget in seconds for ordinary measurements
WALK_MOST = 900.0           # longer budget for crossing a map, also the step driver's extra wait for a probe
GAMEPAD_PREFERENCES = "g_input_gamepad_globals"
CONTROL, PLAYERS = "g_player_control_globals", "g_player_records"
OBJECTS, VOICE, VOICE_ENGINE = "g_object_headers", "g_voice_globals", "g_voice_xhv"
LANGUAGE, MAP_GLOBALS, SCENARIO = "g_game_language", "g_globals_tag", "g_scenario"
ENGINE = "g_multiplayer_match_state"
# PROFILE is relative to the player slot (s_player_slot_view). LOOKS_AT is relative to the profile.
PROFILE, PROFILE_SIZE = 0x18, 0x1e0
LOOKS_AT, LOOKS_SIZE = 0x118, 8                         # four colors, model, two emblem parts, emblem flag
# the gamepad preferences (s_gamepad_preferences) and the mapped input after the four of them (s_player_control_gamepad_state)
PREFERENCES_SIZE, MAPPED, MAPPED_SIZE = 0x1c, 0x70, 0x50
# The player control globals (s_player_control_globals_view) have one entry for each local player, from CONTROL_FIRST.
# In an entry: the unit, the view's angles with the movement after them, and whether the view can level itself.
CONTROL_FIRST, CONTROL_SIZE = 0x14, 0x94
CONTROL_UNIT, CONTROL_ANGLES, CONTROL_LEVELS = 0x0, 0x10, 0x30
# In s_player_datum, PLAYER_LOOKS starts at appearance. Its first LOOKS_SIZE bytes match LOOKS_AT in a profile.
PLAYER_LOOKS = 0x84
PLAYER_SIZE, PLAYER_UNIT, PLAYERS_MOST = 0x21c, 0x2c, 16
HEADER_SIZE = 0xc                                       # bytes per object header
UNIT_LIFE, UNIT_WEAPONS, UNIT_GRENADES = 0xec, 0x218, 0x23e     # body and shield; four weapons; two kinds of grenade
# In the map's globals (MAP_GLOBALS): the spoken language and the tag of the multiplayer rules. RULES_DATA is in that tag
# and leads to the rules' data. RULES_OBJECTS is in that data and leads to the list of vehicles and weapon stations.
MAP_LANGUAGE = 0xac
RULES_TAG, RULES_DATA, RULES_OBJECTS = 0x16c, 0xc, 0x74
# Test the eight analog buttons and both thumbstick clicks. Skip the D-pad, Start and Back.
TRIED = BUTTONS[:8] + BUTTONS[14:]
# input_apply_layouts's switch: what (left x, left y, right x, right y) drive for each stick layout
AXES = (("side", "ahead", "turn", "look"), ("turn", "look", "side", "ahead"),
        ("turn", "ahead", "side", "look"), ("side", "look", "turn", "ahead"))
TICKS = 30.0                                            # ticks per game second assumed by the measurements
# the campaign's kept state (s_game_state_globals, game_state_memory.h) and,
# in the game options, the difficulty and the map's name
STORE, STORE_SAVED, STORE_TIME, DIFFICULTY, MAP_NAME = "g_game_state_globals", 0x2, 0x2518, 0x132, 0x24
