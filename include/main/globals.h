/* The running game's shared state. Globals start at g_current_game near the end, grouped by subject.
   See s_current_game for the map and rules, s_multiplayer_match_state for the match and scores,
   s_loaded_scenario for map placements and s_structure_bsp_tag for level geometry.
   A tag is a named block of game data stored in the map. The globals tag (s_tag_header_globals)
   supplies shared settings. The scenario says what the map contains and where it goes.
   The records after the level geometry cover the display, sound, controllers, AI, memory and networking.
   Some records show only the fields their readers use. In these views, a byte array can stand for
   fields that another file reads individually. A number after unknown gives the byte offset in hex. */

#ifndef GLOBALS_H
#define GLOBALS_H

#include "saved_game_variant_types.h"
#include "object_kinds.h"
#include "transport_and_bandwidth.h"
#include "base_definitions.h"
#include "real_math_types.h"
#include "screen_flash.h"
#include "camera_damage_settings.h"
#include "network_configuration_records.h"
#include "input_gamepads.h"
#include "data_array.h"
#include "physical_memory.h"
#include "sound_permutation_choice.h"
#include "layout_checks.h"
#include "tag_links.h"
#include "machine_address.h"
#include "structure_geometry.h"
#include "player_input_lifecycle.h"
#include "physical_memory_bounds.h"
#include "campaign_players.h"
#include <string.h>

/* The build number in network sessions, map caches and saved results. */
enum { k_game_build_number = 0x2651 };

/* The kind of game that runs. The main menu runs as a game too. Slayer, Oddball and the other rules of a
   multiplayer match are game types (e_match_engine). */
enum e_game_mode
{
	_game_mode_campaign_level = 1,
	_game_mode_multiplayer = 2,
	_game_mode_main_menu = 3
};

/* A match has up to sixteen players. Each local player has a camera and a view. */
enum
{
	k_variant_player_limit = 0x10,
	k_variant_team_limit = 8,
	k_local_player_limit = 4,
	k_session_player_id_size = 12,
	k_game_options_player_configuration_size = 0x90
};

/* A structure BSP is a part of the level's geometry that loads as a whole (s_structure_bsp_tag).
   A tree of planes divides its space (binary space partitioning). It is divided into clusters, about one
   for each room. A visibility mask has one bit per cluster of the loaded BSP. */
enum
{
	k_maximum_clusters = 512,
	k_game_cluster_mask_words = k_maximum_clusters / 32
};

/* Positions in g_game_state_module_callback_table, and its length. The save callbacks come first, then the
   two passes over the modules when loading a game. */
enum
{
	k_first_before_load_callback = 5,
	k_first_after_load_callback = 10,
	k_game_state_module_callback_count = 30
};

/* Both random seeds in s_random_globals advance by the same rule. The upper half of the result supplies the sample. */
enum
{
	k_random_result_shift = 16,
	k_random_multiplier = 1664525,
	k_random_increment = 1013904223
};
enum { k_random_unit_vector_count = 1026 };

/* One bit per behavior type, as in s_behavior_type_set (actor_behavior_choice.h). */
enum { k_actor_behavior_mask_words = 5 };

/* The four edges of the heads-up display (HUD) light up to show where damage came from. */
enum e_damage_indicator
{
	_damage_indicator_above = 0,
	_damage_indicator_left,
	_damage_indicator_below,
	_damage_indicator_right,
	k_damage_indicator_count
};

/* A tick is one update of the game. The game clock starts at tick zero on each map.
   Speed changes alter the length of a tick in game time. The number of ticks per real second stays the same. */
struct s_game_time_globals
{
	bool active;
	byte is_paused;
	short ticks_per_second;
	real seconds_per_tick;
	long game_time;  /* Ticks since the start of the map. */
	real scale;  /* 1 at normal speed. */
	real leftover_ticks;  /* Fraction carried to the next frame. */
	real speed_timer;  /* Seconds since the speed change began. */
	real speed_duration;  /* Seconds to blend from speed_initial to speed_final, zero when idle. */
	real speed_initial;
	real speed_final;
};

enum
{
	k_loadout_representation_count = 2,
	k_player_loadout_size = 0x1c,  /* an s_player_loadout (game_option_records.h) */
	k_map_path_length = 0x104  /* includes the terminator */
};

/* One s_session_player in the starting roster. For active players, game_results_start copies
   the key and settings as bytes, finds or adds the machine address and stores its table index.
   See game_option_records.h for the full settings and both campaign loadouts. */
struct s_game_options_player
{
	bool active;
	byte has_left_game;
	short index;  /* Local player number. */
	long controller;
	byte machine[sizeof(s_machine_address)];  /* Ethernet address. Zero for departed players and local additions. */
	byte id[k_session_player_id_size];
	byte unknown1a[2];
	byte configuration[k_game_options_player_configuration_size];  /* Name, appearance, team and skill. */
	byte loadouts[k_loadout_representation_count][k_player_loadout_size];
};
CHECK_SIZE(s_game_options_player, 0xe4);
CHECK_OFFSET(s_game_options_player, id, 0xe);
CHECK_OFFSET(s_game_options_player, configuration, 0x1c);
CHECK_OFFSET(s_game_options_player, loadouts, 0xac);

/* The running game: its map, rules, machines and players, the countdowns to a revert or the end, and the
   clusters in sight. From game_mode through the four bytes after the roster it is a copy of s_game_options.
   Applying options clears unused_option_flag and can reset an invalid variant.
   The rules at variant_header are an s_game_variant (game_variant_validation.h). */
struct s_current_game
{
	byte is_initializing_map;
	byte map_active;
	short active_bsp_index;  /* NONE before the first structure loads. */
	byte unknown04[4];

	long game_mode;  /* e_game_mode. Sessions also allow 4 and 5 without a roster. */
	char simulation_mode;  /* Local (1), synchronous client/host (2/3), distributed client/host (4/5). Sessions also allow 0. */
	byte network_session_type_plus_one;  /* Session type plus one, zero without a session. */
	short ticks_per_second;  /* Normal rate before speed changes. */
	long game_id_low;  /* The two halves of the random game ID shared by all machines. */
	long game_id_high;
	byte initial_random_state[sizeof(long)];
	long campaign_id;
	long map_id;
	char map_path[k_map_path_length];
	short starting_bsp_index;
	byte pad_12a[2];
	bool unused_option_flag;
	byte pad_12d[3];
	bool script_flag_570;  /* Returned by script function 570. */
	byte unknown131;
	short difficulty;  /* Easy through Legendary, 0 to 3. */
	union
	{
		bool is_cooperative;
		byte is_cooperative_byte;
	};
	bool is_solo_start;  /* The menu sets it for a solo campaign. The next level clears it. */
	byte pad_136[2];

	long hopper_index;  /* Matchmaking playlist (hopper), or NONE. */
	byte variant_header[k_game_variant_engine_offset];
	long engine_index;  /* e_match_engine. */
	union
	{
		dword rule_flags;
		struct
		{
			dword teams_enabled : 1;
			dword motion_sensor_enabled : 1;
			dword camouflage_enabled : 1;
			dword other_rule_flags : 9;  /* See e_variant_rule_bit in game_variant_validation.h. */
			dword has_damage_bonus : 1;
			dword has_damage_resistance : 1;
		} variant_flags;
	};
	long round_limit;  /* 0 to 3 select 1, 2, 4 or 6 rounds. 4 to 6 select first to 2, 3 or 4 wins. */
	long score_to_win;  /* 0 disables the score target. */
	/* Seconds, zero for an untimed round. */
	union
	{
		long round_time_limit;
		short round_time_limit_low;
	};
	long menu_setting_0e;  /* Menu option 0x0e accepts values from 0 to 2. Its effect on play is unknown. */
	byte unknown198[0x1b0 - 0x198];
	long menu_setting_0f;  /* Menu option 0x0f accepts values from 0 to 16. Its effect on play is unknown. */
	long living_player_limit;  /* Per team or shared in individual games. Zero for no limit. */
	long lives_per_round;  /* 0 for unlimited lives. */
	long respawn_time;  /* Seconds. */
	long suicide_penalty_time;  /* Extra seconds before respawn. */
	long shield_mode;  /* Normal, none or triple. */
	byte unknown1c8[0x1e0 - 0x1c8];
	long team_scoring;  /* 0 adds up points. 1 and 2 raise the team score to the lowest or highest player score. */
	long team_respawn_mode;  /* With a teammate, in waves or individually. */
	long betrayal_penalty_time;  /* Extra seconds before respawn. */
	long reserved_zero;  /* A nonzero value invalidates the variant. */
	long team_limit;  /* Maximum teams the game fills automatically. Zero allows eight. */
	byte unknown1f4[0x208 - 0x1f4];
	/* Zero keeps the map's vehicles, weapon set and starting weapons or the usual respawn delay. */
	signed char vehicle_respawn_rate;
	byte vehicle_choices[0x210 - 0x209];  /* Map placement kinds 1 to 7 select entries 0 to 6. */
	union
	{
		char map_pickup_palette;
		signed char signed_map_pickup_palette;
	};
	signed char weapon_respawn_rate;
	union
	{
		char primary_starting_weapon;
		byte primary_starting_weapon_byte;
	};
	char secondary_starting_weapon;
	byte unknown214[0x22c - 0x214];

	/* The rules of a single game type. Each type reads the same bits as rules of its own, so most have a view here.
	   Slayer tests engine_flags with masks in game_engine_defaults.cpp. */
	union
	{
		byte engine_flags;
		struct
		{
			dword : 4;
			dword carrier_can_use_vehicles : 1;
			dword : 27;
		} flag_and_bomb_rules;  /* e_variant_engine_bit in game_variant_validation.h names the other bits. */
		struct
		{
			dword carrier_can_use_vehicles : 1;
			dword carrier_camouflage : 1;
			dword carrier_damage_resistance : 1;
			dword : 29;
		} oddball_rules;
		struct
		{
			/* Exactly one team or, in individual games, one player must occupy the hill. */
			dword uncontested_scoring : 1;
			/* All teammates in the hill qualify. Otherwise the longest stay wins, ties going
			   to the higher slot. Only the last selected player's timer restarts at one tick. */
			dword all_occupants_score : 1;
			dword extra_damage : 1;
			dword damage_resistance : 1;
			dword camouflage : 1;
			dword : 27;
		} hill_traits;
		struct
		{
			dword motion_sensor_on : 1;
			dword extra_shields : 1;
			dword camouflage : 1;
			dword bystander_kill_penalty : 1;  /* Costs the killer a point if neither player is a Juggernaut. */
			dword extra_damage : 1;
			dword infinite_ammunition : 1;
			dword damage_resistance : 1;
			dword : 25;
		} juggernaut_rules;
		struct
		{
			word territory_count;
			short territory_neutralization_time;  /* Seconds. */
		};
	};
	union
	{
		long reset_time;  /* Seconds until a dropped flag or bomb returns home.
		   Nearby eligible players pause the countdown unless the bomb is armed.
		   Zero still waits for the first step. */
		struct
		{
			union
			{
				/* One setting of the game type. Each type reads it by its own name. */
				short hill_move_seconds;  /* King of the Hill. Zero keeps the hill in place. */
				short territory_capture_time;  /* Territories, in seconds. */
				short juggernaut_speed;  /* Juggernaut, an e_juggernaut_speed (juggernaut.cpp). */
				short ball_count;  /* Oddball. */
			};
			short ball_carrier_damage;  /* In Oddball. 0 gives the carrier extra damage, 1 does not. */
		};
	};
	/* In flag and bomb games these two shorts hold one long for carrier speed.
	   Carrier speed is 0 for 75 percent, 1 for normal and 2 for 125 percent. */
	short ball_carrier_speed;
	short ball_marker_mode;  /* 0 marks loose and enemy-held balls, 1 only loose ones. 2 and 3 mark none. */
	byte carrier_damage_mode[sizeof(long)];  /* 0 gives the flag or bomb carrier extra damage, 1 does not. */
	long objective_marker_mode;  /* Friendly flags show when dropped away from home (0), always (1)
	   or away from home (2). Enemy bombs show always (0), dropped away from home (1) or fully charged (2).
	   Mode 3 hides both. Enemy flags and friendly bombs ignore this setting.
	   Friendly carriers hide the item marker. Uncarried neutral items show except in mode 3.
	   On an enemy carrier away from home, neutral items follow the rules above for their type. */
	long team_mode;  /* 0 for one per team, 1 for a single defender, 2 for a neutral item. */
	/* Assault uses seconds for both the arming delay and the fuse. */
	short bomb_arming_time;
	short bomb_fuse_time;  /* Fuse in seconds. Zero starts at 10 but the marker uses 5.
	   Each step caps the remaining time at max(reset_time, 5). */
	byte variant_settings_tail[0x26c - 0x248];

	long menu_reason;  /* Why the main menu opened, an e_menu_open_reason (window_manager.h). */
	long machine_mask;  /* Bit i marks machines[i] in use. */
	s_machine_address machines[k_variant_player_limit];
	byte local_machine_valid;
	s_machine_address local_machine;
	byte unknown2db;
	s_game_options_player players[k_variant_player_limit];
	byte unknown111c[4];

	byte is_running;
	bool is_reverting;
	byte unknown1122[2];
	long revert_ticks_left;
	bool finish_countdown_started;
	bool finish_sound_faded;
	byte unknown112a[2];
	long finish_ticks_left;
	long active_ragdoll_count;
	byte unknown1134[4];

	/* game_clusters_update marks clusters visible to any player and to local players in separate masks.
	   Both use the menu camera in the main menu and can include the scripted view. Active clusters
	   include those visible to any player or from the focus and, with AI active, those with awake actors. */
	dword visible_clusters[k_game_cluster_mask_words];
	dword locally_visible_clusters[k_game_cluster_mask_words];
	dword active_clusters[k_game_cluster_mask_words];
	bool includes_camera_visibility;
	byte unknown11f9;
	short focus_type;  /* Scripted focus for active clusters, an e_game_focus from game_loop.h. */
	union
	{
		long focus_object_index;
		short focus_cluster_index;
	};
};
CHECK_SIZE(s_current_game, 0x1200);
CHECK_OFFSET(s_current_game, game_mode, 8);
CHECK_OFFSET(s_current_game, map_path, 0x24);
CHECK_OFFSET(s_current_game, starting_bsp_index, 0x128);
CHECK_OFFSET(s_current_game, unused_option_flag, 0x12c);
CHECK_OFFSET(s_current_game, is_cooperative_byte, 0x134);
CHECK_OFFSET(s_current_game, is_solo_start, 0x135);
CHECK_OFFSET(s_current_game, variant_header, 0x13c);
CHECK_OFFSET(s_current_game, engine_index, 0x180);
CHECK_OFFSET(s_current_game, rule_flags, 0x184);
CHECK_OFFSET(s_current_game, round_limit, 0x188);
CHECK_OFFSET(s_current_game, score_to_win, 0x18c);
CHECK_OFFSET(s_current_game, round_time_limit_low, 0x190);
CHECK_OFFSET(s_current_game, menu_setting_0e, 0x194);
CHECK_OFFSET(s_current_game, menu_setting_0f, 0x1b0);
CHECK_OFFSET(s_current_game, respawn_time, 0x1bc);
CHECK_OFFSET(s_current_game, suicide_penalty_time, 0x1c0);
CHECK_OFFSET(s_current_game, shield_mode, 0x1c4);
CHECK_OFFSET(s_current_game, team_scoring, 0x1e0);
CHECK_OFFSET(s_current_game, team_respawn_mode, 0x1e4);
CHECK_OFFSET(s_current_game, betrayal_penalty_time, 0x1e8);
CHECK_OFFSET(s_current_game, reserved_zero, 0x1ec);
CHECK_OFFSET(s_current_game, team_limit, 0x1f0);
CHECK_OFFSET(s_current_game, vehicle_respawn_rate, 0x208);
CHECK_OFFSET(s_current_game, vehicle_choices, 0x209);
CHECK_OFFSET(s_current_game, map_pickup_palette, 0x210);
CHECK_OFFSET(s_current_game, weapon_respawn_rate, 0x211);
CHECK_OFFSET(s_current_game, primary_starting_weapon, 0x212);
CHECK_OFFSET(s_current_game, secondary_starting_weapon, 0x213);
CHECK_OFFSET(s_current_game, objective_marker_mode, 0x23c);
CHECK_OFFSET(s_current_game, team_mode, 0x240);
CHECK_OFFSET(s_current_game, bomb_arming_time, 0x244);
CHECK_OFFSET(s_current_game, bomb_fuse_time, 0x246);
CHECK_OFFSET(s_current_game, variant_settings_tail, 0x248);
CHECK_OFFSET(s_current_game, menu_reason, 0x26c);
CHECK_OFFSET(s_current_game, machine_mask, 0x270);
CHECK_OFFSET(s_current_game, machines, 0x274);
CHECK_OFFSET(s_current_game, local_machine_valid, 0x2d4);
CHECK_OFFSET(s_current_game, local_machine, 0x2d5);
CHECK_OFFSET(s_current_game, players, 0x2dc);
CHECK_OFFSET(s_current_game, is_running, 0x1120);
CHECK_OFFSET(s_current_game, active_ragdoll_count, 0x1130);
CHECK_OFFSET(s_current_game, revert_ticks_left, 0x1124);
CHECK_OFFSET(s_current_game, visible_clusters, 0x1138);
CHECK_OFFSET(s_current_game, locally_visible_clusters, 0x1178);
CHECK_OFFSET(s_current_game, active_clusters, 0x11b8);
CHECK_OFFSET(s_current_game, includes_camera_visibility, 0x11f8);

/* Which player each local user controls: the start of s_players_globals (player_lifecycle.h). players_by_user holds
   a player index for each, or NONE for an unassigned local user. */
struct s_local_player_assignments
{
	long player_count;  /* Reserved slots do not count. Rejoining counts even with the departure flag set. */
	bool every_player_is_dead;
	bool any_player_dead;
	byte control_disabled;  /* Scripts and cutscenes can hand control of a player to an actor. */
	byte allows_look_only;  /* A local player can only turn the view. */
	short user_count;
	short bound_gamepad_count;
	long players_by_user[k_local_player_limit];
};

CHECK_OFFSET(s_local_player_assignments, every_player_is_dead, 4);
CHECK_OFFSET(s_local_player_assignments, any_player_dead, 5);
CHECK_OFFSET(s_local_player_assignments, control_disabled, 6);
CHECK_OFFSET(s_local_player_assignments, user_count, 8);

/* A script's pending checkpoint request. Ordinary saves need three consecutive safe checks.
   Timed requests can expire after eight seconds. Wait-until-safe requests never expire.
   Forced and cutscene saves skip safety checks. Only cutscene saves proceed during a cutscene. */
struct s_checkpoint_sequence_globals
{
	long stage;  /* Idle (0), timed, wait until safe, forced or cutscene, in increasing priority. */
	long retry_delay_ticks;
	long start_time;  /* Game tick when the request began. */
	short safe_check_count;  /* Consecutive successful safety checks. */
	long blocking_object_index;  /* Object found by the last safety check, or NONE. A new request leaves this unchanged. */
};

/* The game keeps separate random sequences for simulation and local effects.
   Menus and matchmaking also draw from the local sequence. */
struct s_random_globals
{
	dword deterministic_seed;
	dword local_seed;  /* Starts from the clock, the system tick count and rand(). */
};
CHECK_SIZE(s_random_globals, 8);
CHECK_OFFSET(s_random_globals, local_seed, 4);

/* Vitality flags at their offsets in s_object_common_datum (object_datum.h).
   With a local unit, the HUD drops scripted waypoints for missing or depleted targets. */
struct s_object_vitality_flags
{
	byte unknown000[0x10a];
	word : 1;
	word shield_damaged : 1;
	word body_depleted : 1;
	word : 13;
};

/* The map keeps a pool of device groups so several devices can share one setting. */
struct s_device_group_globals
{
	s_record_pool *groups;
	bool initialized;
};

enum { k_machine_portal_limit = 512 };

/* One bit per structure portal, set when open. The map sets the initial state. */
struct s_machine_portal_mask
{
	byte open_bits[k_machine_portal_limit / 8];
};

/* Team per base. Read each word as a signed short for NONE (unassigned). */
struct s_team_designator_map
{
	enum { k_team_designator_count = 9 };
	word team_indices[k_team_designator_count];
};

/* What a player's markers on the HUD show: the place of death and a brief activity such as firing or damage.
   marker_activity is the current activity and queued_activity the queued one. Both are e_marker_activity codes
   (player_hud_markers.h).
   Both death marker timers start at the respawn delay. Each machine clears the marker when time runs out.
   The host sends the position and signed duration. Clients restart both timers locally.
   A death without a unit has no position. The HUD reads the unsigned timers and current activity as signed
   values. Distributed clients take the current activity from the host. Elsewhere the queue advances
   when activity_ticks_remaining reaches zero or a third distinct activity arrives. During a hit, the new
   activity replaces the queued one instead. Clearing the activity clears the queue. */
struct s_game_engine_player_state
{
	byte has_death_marker;
	byte unknown01[3];
	point3f death_position;
	word death_marker_duration_ticks;
	word death_marker_remaining_ticks;
	byte marker_activity;
	byte activity_ticks_remaining;  /* Ticks left on this activity. */
	char queued_activity;
	byte unknown17;
};

/* Start of the game type's private state in the match. Each game type supplies its own layout and can use
   more space from here on. These nine longs are all that Oddball uses (s_oddball_state in
   game_engine_defaults.h). Hill clears 0x1dc bytes and Territories clears 0x118. */
struct s_game_type_state_prefix
{
	enum { k_prefix_long_count = 9 };
	long values[k_prefix_long_count];
};

/* The match pairs an entrance and exit with the same marker number. */
struct s_teleporter
{
	long entrance_marker_index;
	long exit_marker_index;
	long recharge_ticks;        /* ticks until the teleporter works again */
	long blocked_message_ticks; /* Blocked attempts to skip before the next warning. */
};
CHECK_SIZE(s_teleporter, 0x10);

/* Standings in display order. Rank is twice the number ahead, plus one for a tie. */
struct s_standings
{
	long players[k_variant_player_limit];
	short teams[k_variant_team_limit];
	char player_ranks[k_variant_player_limit];
	char team_ranks[k_variant_team_limit];
	short player_count;
	short team_count;
};
CHECK_SIZE(s_standings, 0x6c);

/* The match stores player and team statistics in a table called the statborg.
   Player score lookup starts at the table header to match the original's code.
   Each record starts four bytes before its s_statborg_player row. */
struct s_player_score_view
{
	byte unknown00[4];
	short round_score;
	byte unknown06[0x1c - 0x6];
};

/* Team score lookup from the same base, after all player strides. */
struct s_team_score_view
{
	byte unknown00[4];
	short round_score;
	byte unknown06[0x12 - 0x6];
};

/* The match reads round scores relative to the table header. See s_statborg for the actual rows. */
struct s_statborg_score_view
{
	s_player_score_view players[k_variant_player_limit];
	s_team_score_view teams[k_variant_team_limit];
	byte unknown250[0x254 - 0x250];
};
CHECK_SIZE(s_player_score_view, 0x1c);
CHECK_SIZE(s_team_score_view, 0x12);
CHECK_SIZE(s_statborg_score_view, 0x254);

/* One player's match statistics. Team rows use the same first nine counters.
   Death and adding round scores to match totals reset kills_this_life and rapid_kill_chain. */
struct s_statborg_player
{
	short round_score;
	short total_score;
	short kills;
	short deaths;
	short suicides;
	short betrayals;
	short assists;
	short rounds_won;
	short betrayal_assists;
	short kills_this_life;
	short rapid_kill_chain;  /* At most four seconds between successive kills. */
	byte unknown16[2];
	long last_kill_time;  /* Game tick of the last kill. Death sets it to NONE. Adding round scores to match totals sets it to zero. */
};

/* The match keeps one set of scores and kill counts per team. */
struct s_statborg_team
{
	short round_score;
	short total_score;
	short kills;
	short deaths;
	short suicides;
	short betrayals;
	short assists;
	short rounds_won;
	short betrayal_assists;
};

/* One player's row, reached from the start of the table instead of its first row, to match the original's code.
   The kill counter skips one s_statborg_player per preceding slot, then the four bytes of the table header. */
struct s_statborg_player_lookup
{
	byte unknown00[4];
	s_statborg_player player;
};
CHECK_SIZE(s_statborg_player_lookup, 0x20);
CHECK_OFFSET(s_statborg_player_lookup, player, 4);

/* Only the counters that player and team rows share travel in score updates.
   s_statborg_columns in multiplayer_score_tracking.cpp indexes these rows by column. */
struct s_statborg
{
	bool valid;
	byte unknown01[3];
	s_statborg_player players[k_variant_player_limit];
	s_statborg_team teams[k_variant_team_limit];
};
CHECK_SIZE(s_statborg_player, 0x1c);
CHECK_OFFSET(s_statborg_player, total_score, 2);
CHECK_OFFSET(s_statborg_player, kills, 0x4);
CHECK_OFFSET(s_statborg_player, deaths, 0x6);
CHECK_OFFSET(s_statborg_player, suicides, 0x8);
CHECK_OFFSET(s_statborg_player, betrayals, 0xa);
CHECK_OFFSET(s_statborg_player, assists, 0xc);
CHECK_OFFSET(s_statborg_player, rounds_won, 0xe);
CHECK_OFFSET(s_statborg_player, betrayal_assists, 0x10);
CHECK_OFFSET(s_statborg_team, kills, 0x4);
CHECK_OFFSET(s_statborg_team, deaths, 0x6);
CHECK_OFFSET(s_statborg_team, suicides, 0x8);
CHECK_OFFSET(s_statborg_team, betrayals, 0xa);
CHECK_OFFSET(s_statborg_team, assists, 0xc);
CHECK_OFFSET(s_statborg_team, rounds_won, 0xe);
CHECK_OFFSET(s_statborg_team, betrayal_assists, 0x10);
CHECK_OFFSET(s_statborg_player, kills_this_life, 0x12);
CHECK_OFFSET(s_statborg_player, rapid_kill_chain, 0x14);
CHECK_OFFSET(s_statborg_player, last_kill_time, 0x18);
CHECK_OFFSET(s_statborg_team, total_score, 2);
CHECK_SIZE(s_statborg_team, 0x12);
CHECK_SIZE(s_statborg, 0x254);
CHECK_OFFSET(s_statborg, players, 4);
CHECK_OFFSET(s_statborg, teams, 0x1c4);

enum { k_netgame_placement_count = 100 };

/* One entry per multiplayer item or vehicle collection placement. Only matching game types get updates. */
struct s_netgame_entry_state
{
	long index;  /* Object index, or NONE. */
	short respawn_time;  /* Seconds left. NONE stops the countdown. Zero tests the respawn condition.
	   Each check decrements a positive count, even one just set. Reaching zero tries a respawn.
	   Occupants or nearby players delay replacement if the placement must destroy the old vehicle. */
	short abandoned_time;  /* Seconds spent abandoned. */
};

/* An objective item tracked by the match, such as a flag, bomb or ball. */
struct s_game_engine_object_entry
{
	long object_index;
	short objective_slot;
	byte unknown06[2];
	long carrier_unit_index;  /* NONE while the item has no carrier. */
	long carrier_player_index;  /* NONE without a player carrier. */
};

enum
{
	k_match_teleporter_limit = 16
};

/* How good one player's connection is, for the rating on the scoreboard. The four values are, in order,
   round-trip delay in ms, assigned packet rate in tenths of a packet per second, receive rate in tenths of a
   kibibit per second (1024 bits per kibibit) and packet loss in percent.
   The host never sets has_optional_samples, so the three optional samples stay zero. */
struct s_player_connection_statistics
{
	bool has_optional_samples;
	byte unknown01;
	short optional_samples[3];
	word values[4];
};
CHECK_SIZE(s_player_connection_statistics, 0x10);
CHECK_OFFSET(s_player_connection_statistics, values, 8);

enum
{
	k_connection_statistics_words = sizeof(s_player_connection_statistics) / sizeof(word),
	k_connection_statistics_longs = sizeof(s_player_connection_statistics) / sizeof(long)
};

/* The network view of the match. The rules use s_game_engine_globals (game_engine_shared_rules.h)
   to read the round clock and the teams of the bases as signed and reach the full statistics,
   equipment and objective tables. */
struct s_multiplayer_match_state
{
	byte flags_and_present_bases[sizeof(dword) + sizeof(word)];
	word chosen_teams;  /* One bit per team chosen for the match. */
	word assigned_bases;  /* One bit per base assigned to a team. */
	word selectable_teams;  /* Teams with a base. */
	word playing_teams;  /* Teams with players still in the match. */
	word participating_teams;  /* Includes teams whose last player left. */
	s_team_designator_map base_teams;  /* Team assignments by base. */
	byte unknown22[2];
	dword globals_entity_index;  /* Match entity, or NONE. */
	long statborg_entity_index;  /* Entity that sends score changes, or NONE. */
	long player_entity_indices[k_variant_player_limit];  /* Simulation entity for each player, or NONE. */

	short round_state;  /* e_match_round_state. */
	word current_round_index;  /* Starts at zero. */
	long round_start_time;  /* Game tick. */
	byte previous_standings[sizeof(s_standings)];
	word round_time;  /* Seconds left, or elapsed seconds up to 32767 in an untimed round. */
	byte unknowne2[2];
	real local_fades[k_local_player_limit];  /* 0 for clear, 1 for black. */
	byte geometry_wait_flags;  /* One bit per view waiting for geometry or lightmaps.
	   The wait keeps the view black while the player has a unit. It can time out. */
	byte geometry_wait_draws[k_local_player_limit];  /* Draws of each view while waiting for geometry. */
	byte unknownf9;
	short inactive_ticks;  /* Consecutive ticks outside active play. */

	s_game_type_state_prefix game_type_state;
	byte game_type_state_tail[0x304 - 0x120];  /* The rest of game_type_state. */
	s_statborg_score_view score_view;
	s_game_engine_player_state players[k_variant_player_limit];
	long update_time;  /* Last game tick the engine checked all player slots for connection updates. */
	s_player_connection_statistics connection_statistics[k_variant_player_limit];
	s_netgame_entry_state netgame_entries[k_netgame_placement_count];

	s_teleporter teleporters[k_match_teleporter_limit];
	long teleporter_count;
	long round_transition_ticks;  /* Time left to show results or wait for the next round. */
	long requested_round_state;  /* e_match_round_state. */
	bool has_finished;
	byte unknownc09[3];
	/* Which cleanup times apply: 0 for up to eight players, 1 for more. At 1 bodies and debris disappear sooner.
	   Items keep the same time. */
	long cleanup_population;
	union
	{
		word match_size_flags;
		byte match_size_flags_low;
		struct
		{
			byte is_large_match : 1;  /* More than eight players. */
			byte : 7;
		};
	};
	byte unknownc12[2];
	long engine_index;
	byte objective_items[0xc9c - 0xc18];  /* Count followed by s_game_engine_object_entry records. */
};
CHECK_SIZE(s_multiplayer_match_state, 0xc9c);
CHECK_OFFSET(s_multiplayer_match_state, round_start_time, 0x70);
CHECK_OFFSET(s_multiplayer_match_state, local_fades, 0xe4);
CHECK_OFFSET(s_multiplayer_match_state, geometry_wait_flags, 0xf4);
CHECK_OFFSET(s_multiplayer_match_state, geometry_wait_draws, 0xf5);
CHECK_OFFSET(s_multiplayer_match_state, inactive_ticks, 0xfa);
CHECK_OFFSET(s_multiplayer_match_state, round_transition_ticks, 0xc00);
CHECK_OFFSET(s_multiplayer_match_state, cleanup_population, 0xc0c);
CHECK_OFFSET(s_multiplayer_match_state, match_size_flags, 0xc10);
CHECK_OFFSET(s_multiplayer_match_state, score_view, 0x304);
CHECK_OFFSET(s_multiplayer_match_state, players, 0x558);
CHECK_OFFSET(s_multiplayer_match_state, connection_statistics, 0x6dc);
CHECK_OFFSET(s_multiplayer_match_state, netgame_entries, 0x7dc);
CHECK_OFFSET(s_multiplayer_match_state, teleporters, 0xafc);
CHECK_OFFSET(s_multiplayer_match_state, engine_index, 0xc14);

/* Multiplayer notice selected for one local user. Changing its type clears
   notice_reset_value and looks up a new definition. */
struct s_local_engine_player
{
	long notice_type;  /* NONE without a notice. */
	union
	{
		byte notice_data[2 * sizeof(long)];
		struct
		{
			long notice_reset_value;  /* No separate read is known. */
			long notice_definition_index;  /* Index in the multiplayer globals, or NONE. */
		};
	};
};

/* The scoreboard and notices for each local user. */
struct s_local_engine_state
{
	/* Counts up to a quarter second rounded to whole ticks, then back down when the scoreboard closes. */
	byte scoreboard_open_ticks[k_local_player_limit];
	byte round_end_updates;  /* Shared end-of-round delay. Each local player with a controller advances it. */
	byte unknown05[3];
	real scoreboard_scroll[k_local_player_limit];  /* Vertical offset in pixels. */
	s_local_engine_player players[k_local_player_limit];
	short talking_ticks[k_local_player_limit][k_variant_player_limit];  /* Ticks heard in a row. */
};

CHECK_OFFSET(s_local_engine_state, scoreboard_open_ticks, 0x0);
CHECK_OFFSET(s_local_engine_state, round_end_updates, 4);
CHECK_OFFSET(s_local_engine_state, scoreboard_scroll, 8);
CHECK_OFFSET(s_local_engine_state, talking_ticks, 0x48);
CHECK_SIZE(s_local_engine_state, 0xc8);

enum { k_player_appearance_word_count = 4 };

/* The player appearance copied into the postgame report. */
struct s_game_results_appearance
{
	dword appearance_words[k_player_appearance_word_count];
};

/* The recorder keeps these entries four bytes before the player views. The first four bytes
   of each entry after the first hold the preceding player's standing and score. */
struct s_game_results_player_record
{
	byte preceding_result[sizeof(dword)];  /* Unused for the first player. */
	byte active;
	byte machine_identity_and_name[0x54 - 0x05];
	s_game_results_appearance appearance;
	byte clan_data[0x2c];  /* Clan name and clan ID, as in s_session_player. */
	char team_index;  /* NONE for an unassigned player. */
	byte handicap_through_rated_playlist[0xb];
	short adjusted_skill_level;
	short hopper_skill_level;
	long rating_points;
};
CHECK_SIZE(s_game_results_player_record, 0xa4);
CHECK_OFFSET(s_game_results_player_record, adjusted_skill_level, 0x9c);
CHECK_OFFSET(s_game_results_player_record, hopper_skill_level, 0x9e);

/* The roster as game_results_get_player_view reads it, starting at s_game_results_player_record::active.
   The snapshot copies the whole view. s_game_results_player reads the settings within it, and
   s_result_player_slot_record uses a signed machine slot for players without a machine. */
struct s_game_results_player_view
{
	byte active;
	byte machine_slot;  /* Machine slot, or 0xff for no machine. */
	byte identity[k_session_player_id_size];
	byte unknown0e[2];
	byte configuration[0x8c - 0x10];  /* Name through clan ID, followed by the rest of the settings. */
	char team_index;
	byte handicap_through_rating_points[0x13];
	char standing;  /* Zero for first place and the starting roster. Later arrivals start at NONE. */
	byte spare_result_byte;
	short score;  /* Low 16 bits of the score. */
};
CHECK_SIZE(s_game_results_player_view, 0xa4);
CHECK_OFFSET(s_game_results_player_view, score, 0xa2);

enum
{
	k_games_played_stat = 0,  /* First counter in a player or team row. */
	k_minimum_result_score = -0x8000,
	k_maximum_result_score = 0x7fff,
	k_results_row_width = 4,
	k_results_slot_count = k_results_row_width * k_results_row_width,
	k_results_player_stride = 0x1b5,  /* 45 statistics + 32 medals + 45 groups of (1 flag word + 7 counters). */
	k_results_statistic_count = 45,
	k_results_damage_categories = 45,
	k_results_category_statistics = 7,
	k_results_pair_statistics = 2,

	/* Start of each group of limits in g_game_results_statistic_table. */
	k_first_damage_range = k_results_statistic_count,
	k_first_pair_range = k_first_damage_range + k_results_category_statistics,
	k_first_medal_range = k_first_pair_range + k_results_pair_statistics
};

/* One recorded statistic. In an update, has_new_value tells the receiver to replace the previous value. */
struct s_game_results_counter
{
	word value : 15;
	word has_new_value : 1;
};

/* The recorder and the network snapshot use the same counter layout (game_results_snapshot.h).
   A player row takes 437 words. It holds 45 statistics and 32 medals, followed by a flag
   and seven counters for each of 45 damage categories.
   Each pair counts kills and deaths against one opponent. Teams have only the ordinary statistics. */
struct s_game_results_counters
{
	enum
	{
		k_results_counter_count = k_results_slot_count *
			(k_results_player_stride + k_results_statistic_count +
			k_results_slot_count * k_results_pair_statistics)
	};

	union
	{
		s_game_results_counter all[k_results_counter_count];
		struct
		{
			s_game_results_counter player_counters[k_results_slot_count][k_results_player_stride];
			s_game_results_counter pairs[k_results_slot_count][k_results_slot_count]
				[k_results_pair_statistics];
			s_game_results_counter team_counters[k_results_slot_count][k_results_statistic_count];
		};
	};
};

/* The match header overlaps the end of the map path and stores the start and end times.
   The last player view extends four bytes past the entries. */
struct s_game_results_player_records
{
	enum { k_result_match_header_bytes = 0x30 };
	byte match_header[k_result_match_header_bytes];
	s_game_results_player_record entries[k_results_slot_count];
	byte last_player_result[sizeof(dword)];
};
CHECK_SIZE(s_game_results_player_records, 0xa74);

struct s_bitmap_tag;
struct s_sound_classes_tag;
struct s_tag_flags;

/* One entry in the map cache. The low half of the tag index selects the entry and the tag group
   determines how to read its data. */
struct s_tag_instance
{
	dword group_tag;  /* Four-character code from e_tag_code. */
	long datum_index;  /* The whole tag index, or NONE for an unused entry. */
	/* The tag's data. Most readers cast bytes to the record of the tag's group. */
	union
	{
		s_tag_flags *flags;
		s_bitmap_tag *bitmap;
		s_sound_classes_tag *sound;
		byte *bytes;
	};
	long size;
};

/* The start of the sound globals block in the globals tag. */
struct s_sound_globals_head
{
	byte unknown00[4];
	dword sound_classes_tag_index;
};

struct s_physics_effect_globals;
struct s_ui_tag_references;
struct s_player_representation;
struct s_damage_table;
struct s_player_look_settings;
struct s_unit_player_settings;
struct s_campaign_path_table;
struct s_campaign_level_table;
struct s_ai_globals_definition;
struct s_unit_action_grenade;

/* The globals tag of the loaded map. Blocks pair a count with the address of the first entry.
   The members named ..._present or has_... are counts too: their readers test them as pointers, just for zero. */
struct s_tag_header_globals
{
	byte unknown00[0xac];
	long language;  /* The map's language for subtitles. */
	byte unknownb0[4];
	s_physics_effect_globals *physics_effect;  /* Optional effect when physics removes an object. */
	byte unknownb8[4];
	s_tag_reference *collision_damage;
	union
	{
		void *sound_globals_present;
		long sound_globals_count;
	};
	union
	{
		s_sound_globals_head *sound_globals_head;
		byte *sound_globals;
	};
	long ai_globals_count;
	s_ai_globals_definition *ai_globals;
	byte unknownd0[4];
	s_damage_table *damage_table;
	byte unknownd8[0xec - 0xd8];
	s_tag_reference *camera_tracks; /* the default camera track, then transition times (s_camera_defaults in camera_modes.cpp) */
	byte unknownf0[0xf4 - 0xf0];
	union
	{
		byte *player_control_bytes;
		s_player_look_settings *player_control_settings;
	};
	void *difficulty_table_present;
	real *difficulty_modifiers;
	union
	{
		void *grenade_types_present;
		long grenade_type_count;
	};
	union
	{
		byte *grenade_types;
		s_unit_action_grenade *action_grenades;
	};
	long render_globals_count;
	byte *render_settings;
	long interface_tag_count;
	s_ui_tag_references *interface_tags;
	byte unknown118[0x134 - 0x118];
	union
	{
		byte *player_information;
		s_unit_player_settings *zoom_settings;
		s_unit_player_settings *player_settings;
	};
	long player_representation_count;
	s_player_representation *player_representations;  /* Player models and first-person arms. */
	byte unknown140[4];
	byte *falling_damage;
	byte unknown148[0x150 - 0x148];
	long material_count;
	byte *materials;
	byte unknown158[8];
	long player_color_count;
	color3f *player_colors;
	byte unknown168[4];
	long multiplayer_globals_tag_index;
	void *has_campaign_paths;
	s_campaign_path_table *campaign_paths;
	void *has_level_definitions;
	s_campaign_level_table *level_definitions;
	byte unknown180[0x184 - 0x180];
	long lighting_parameters_index;  /* Default when the scenario specifies NONE. */
};
CHECK_OFFSET(s_tag_header_globals, language, 0xac);
CHECK_OFFSET(s_tag_header_globals, physics_effect, 0xb4);
CHECK_OFFSET(s_tag_header_globals, collision_damage, 0xbc);
CHECK_OFFSET(s_tag_header_globals, sound_globals_count, 0xc0);
CHECK_OFFSET(s_tag_header_globals, sound_globals, 0xc4);
CHECK_OFFSET(s_tag_header_globals, ai_globals_count, 0xc8);
CHECK_OFFSET(s_tag_header_globals, ai_globals, 0xcc);
CHECK_OFFSET(s_tag_header_globals, grenade_type_count, 0x100);
CHECK_OFFSET(s_tag_header_globals, action_grenades, 0x104);
CHECK_SIZE(s_tag_header_globals, 0x188);
CHECK_OFFSET(s_tag_header_globals, sound_globals_present, 0xc0);
CHECK_OFFSET(s_tag_header_globals, sound_globals_head, 0xc4);
CHECK_OFFSET(s_tag_header_globals, damage_table, 0xd4);
CHECK_OFFSET(s_tag_header_globals, camera_tracks, 0xec);
CHECK_OFFSET(s_tag_header_globals, player_control_bytes, 0xf4);
CHECK_OFFSET(s_tag_header_globals, player_control_settings, 0xf4);
CHECK_OFFSET(s_tag_header_globals, difficulty_table_present, 0xf8);
CHECK_OFFSET(s_tag_header_globals, difficulty_modifiers, 0xfc);
CHECK_OFFSET(s_tag_header_globals, grenade_types_present, 0x100);
CHECK_OFFSET(s_tag_header_globals, grenade_types, 0x104);
CHECK_OFFSET(s_tag_header_globals, render_globals_count, 0x108);
CHECK_OFFSET(s_tag_header_globals, render_settings, 0x10c);
CHECK_OFFSET(s_tag_header_globals, interface_tag_count, 0x110);
CHECK_OFFSET(s_tag_header_globals, interface_tags, 0x114);
CHECK_OFFSET(s_tag_header_globals, player_information, 0x134);
CHECK_OFFSET(s_tag_header_globals, zoom_settings, 0x134);
CHECK_OFFSET(s_tag_header_globals, player_settings, 0x134);
CHECK_OFFSET(s_tag_header_globals, player_representation_count, 0x138);
CHECK_OFFSET(s_tag_header_globals, player_representations, 0x13c);
CHECK_OFFSET(s_tag_header_globals, falling_damage, 0x144);
CHECK_OFFSET(s_tag_header_globals, material_count, 0x150);
CHECK_OFFSET(s_tag_header_globals, materials, 0x154);
CHECK_OFFSET(s_tag_header_globals, player_color_count, 0x160);
CHECK_OFFSET(s_tag_header_globals, player_colors, 0x164);
CHECK_OFFSET(s_tag_header_globals, multiplayer_globals_tag_index, 0x16c);
CHECK_OFFSET(s_tag_header_globals, has_campaign_paths, 0x170);
CHECK_OFFSET(s_tag_header_globals, campaign_paths, 0x174);
CHECK_OFFSET(s_tag_header_globals, has_level_definitions, 0x178);
CHECK_OFFSET(s_tag_header_globals, level_definitions, 0x17c);
CHECK_OFFSET(s_tag_header_globals, lighting_parameters_index, 0x184);

/* A base, objective or teleporter endpoint. For flags and bombs, bits 0 to 2 select
   one item per team, one defending team or a neutral item, respectively. */
struct s_marker_entry
{
	point3f position;
	byte facing_angle[sizeof(real)];  /* Yaw in radians. */
	short marker_type;
	short team_designator;  /* Base for a flag goal. */
	short marker_number;  /* Identifies a numbered objective or pairs a teleporter entrance and exit. */
	word flags;
	byte unknown18[8];
};

struct s_scenery_placement;
struct s_scenario_palette_entry;
struct s_scenario_unit_placement;
struct s_scenario_equipment_view;
struct s_scenario_device_group;
struct s_scenario_machine_placement;
struct s_scenario_control_view;
struct s_scenario_light_fixture_view;
struct s_sound_emitter_placement;
struct s_light_placement;
struct s_scenario_recorded_animation;
struct s_seat_filter;
struct s_spawn_influence_settings;
struct s_scenario_crate_view;
struct s_scenario_flock;
struct s_bsp_transition_volume_reference;
struct s_scenario_interpolator;
struct s_placed_light_kind;
struct s_scenario_trigger_volume;
struct s_scenario_netgame_equipment;
struct s_squad_tree_group_definition;
struct s_squad_placement_definition;
struct s_squad_tree_squad_definition;
struct s_scenario_firing_zone;
struct s_hs_expression_node;
struct s_hs_script;
struct s_scenario_scripting_data;
struct s_hs_global;
struct s_cutscene_title_definition;
struct s_structure_bsp_reference;
struct s_cutscene_flag;          /* cutscene_points.h */
struct s_cutscene_camera_point;
struct s_scenario_order;
struct s_ai_scene;
struct s_ai_trigger;
struct s_weapon_rule;
struct s_bsp_switch_trigger;
struct s_scenario_screen_effect;

struct s_fog_entry;
struct s_planar_fog_entry;

/* A place in the map where a player can start or respawn. player_choose_spawn_location picks one.
   The first player start selects which campaign loadout carries over. Model 1 selects the alternate.
   For the player model itself, player_configuration_verify skips starts without a model. */
struct s_scenario_starting_location
{
	point3f position;
	real yaw;  /* Radians. */
	byte unknown10[0x2c - 0x10];
	short representation_index;  /* Campaign player model, or NONE. */
	byte unknown2e[0x34 - 0x2e];
};
CHECK_SIZE(s_scenario_starting_location, 0x34);
CHECK_OFFSET(s_scenario_starting_location, representation_index, 0x2c);

/* The scenario tag of the current map. Each structure reference names one BSP.
   g_scenario_loaded_structure is the index of the active reference, or NONE.
   Kill volumes refer to trigger volumes by index.
   Each placement and palette block starts with a count followed by a pointer.
   The object type supplies both block offsets and the size of one placement. */
struct s_loaded_scenario
{
	byte unknown00[8];
	long sky_count;
	s_tag_reference *skies;
	short type;                            /* an e_map_type (map_types.h) */
	/* Bit 1 gives clusters without a sky the first sky. In Capture the Flag and Assault, bit 3 starts base
	   assignment with the first playing team among teams 0 through 6, or team 0 if none qualifies.
	   Without it, assignment starts with the defender or team 0 if there is no defender.
	   Bit 5 lets players first spawn with the loadout saved for them.
	   Bit 7 opens a campaign map from white instead of black. */
	byte flags;
	byte unknown13[0x1c - 0x13];
	real north_angle;  /* Radians. */
	byte unknown20[0x48 - 0x20];
	long object_name_count;
	byte *object_names;

	/* A placement gives an object's position and an index into its palette, a list of object tags. */
	long scenery_placement_count;
	s_scenery_placement *scenery_placements;
	long scenery_palette_count;
	s_scenario_palette_entry *scenery_palette;
	long biped_placement_count;
	s_scenario_unit_placement *biped_placements;
	long biped_palette_count;
	s_scenario_palette_entry *biped_palette;
	long vehicle_placement_count;
	s_scenario_unit_placement *vehicle_placements;
	long vehicle_palette_count;
	byte *vehicle_palette;  /* Seat selection steps through s_scenario_palette_entry records by byte offset. */
	long equipment_placement_count;
	s_scenario_equipment_view *equipment_placements;
	long equipment_palette_count;
	s_scenario_palette_entry *equipment_palette;
	long weapon_placement_count;
	byte *weapon_placements;  /* s_scenario_weapon_view in weapons.cpp, 0x54 bytes each. */
	long weapon_palette_count;
	byte *weapon_palette;  /* s_scenario_palette_entry in scenario_object_placement.h. */

	long device_group_count;
	s_scenario_device_group *device_groups;
	long machine_placement_count;
	s_scenario_machine_placement *machine_placements;
	long machine_palette_count;
	s_scenario_palette_entry *machine_palette;
	long control_placement_count;
	s_scenario_control_view *control_placements;
	long control_palette_count;
	s_scenario_palette_entry *control_palette;
	long light_fixture_placement_count;
	s_scenario_light_fixture_view *light_fixture_placements;
	long light_fixture_palette_count;
	s_scenario_palette_entry *light_fixture_palette;
	long sound_scenery_placement_count;
	s_sound_emitter_placement *sound_scenery_placements;
	long sound_scenery_palette_count;
	s_scenario_palette_entry *sound_scenery_palette;
	long light_placement_count;
	s_light_placement *light_placements;
	long light_palette_count;
	s_placed_light_kind *light_palette;

	long starting_profile_count;
	byte *starting_profiles;
	long starting_location_count;
	s_scenario_starting_location *starting_locations;
	byte trigger_volume_count[sizeof(long)];
	union
	{
		s_scenario_trigger_volume *trigger_volume_entries;
		byte *trigger_volumes;
	};
	long recorded_animation_count;
	s_scenario_recorded_animation *unit_recordings;
	long marker_count;
	s_marker_entry *marker_entries;

	/* Multiplayer placements select item and vehicle collections. The match tracks their respawns. */
	long netgame_equipment_count;
	union
	{
		byte *netgame_equipment_data;
		s_scenario_netgame_equipment *netgame_equipment;
	};
	/* Starting weapons by game type (s_weapon_rule in multiplayer_starting_weapons.cpp). */
	long starting_weapon_rule_count;
	s_weapon_rule *starting_weapon_rules;
	/* Volumes that switch to another BSP when a player enters them (player_relocation.h). */
	long bsp_switch_trigger_count;
	s_bsp_switch_trigger *bsp_switch_triggers;
	byte unknown138[0x144 - 0x138];
	s_tag_reference *decal_palette;
	byte unknown148[0x150 - 0x148];

	/* AI placements and the zones that hold their firing positions. */
	long style_count;
	byte *styles;
	long group_count;
	union
	{
		byte *squad_groups;
		s_squad_tree_group_definition *groups;
	};
	long squad_count;
	union
	{
		byte *squad_bytes;
		s_squad_placement_definition *squads;
		s_squad_tree_squad_definition *squad_tree;
	};
	long zone_count;
	union
	{
		byte *zones;
		s_scenario_firing_zone *candidate_zones;
	};
	long ai_scene_count;
	s_ai_scene *ai_scenes;
	long character_count;
	union
	{
		byte *characters;
		s_tag_reference *character_references;
	};
	byte unknown180[0x198 - 0x180];

	/* Command scripts use the name at the start of each 0x28-byte entry to find a recording. */
	long recording_name_count;
	char *recording_names;  /* Command scripts read names from records 0x28 bytes apart. */
	byte unknown1a0[0x1b4 - 0x1a0];
	long script_literal_data; /* Add this address to each string expression's source offset. */
	long script_count;
	union
	{
		s_hs_script *scripts;
		byte *script_data;
	};
	long global_count;
	union
	{
		byte *global_data;
		s_hs_global *globals;
	};
	byte unknown1c8[0x1d0 - 0x1c8];
	long string_binding_skip_block_count; /* A positive count skips string binding only when there are no scripts. */
	byte unknown1d4[4];
	long scripting_data_count;
	s_scenario_scripting_data *scripting_data;

	long cutscene_flag_count;
	s_cutscene_flag *cutscene_flags;
	long camera_point_count;
	s_cutscene_camera_point *camera_points;
	long title_count;
	s_cutscene_title_definition *cutscene_titles;
	byte unknown1f8[0x204 - 0x1f8];
	long title_strings_index;  /* String list for cutscene titles. */
	byte unknown208[0x20c - 0x208];
	long hud_messages_tag_index;  /* the texts and timed messages of the map, or NONE */

	long structure_count;
	union
	{
		s_structure_bsp_reference *structure_references;
		byte *structures;
	};
	byte unknown218[0x22c - 0x218];
	s_seat_filter *seat_filters;
	long kill_volume_count;
	short *kill_volume_triggers;  /* Trigger volume index for each kill volume, or NONE to skip it. */
	long expression_node_count;
	s_hs_expression_node *expression_nodes;
	long order_count;
	union
	{
		byte *order_data;
		s_scenario_order *orders;
	};
	long ai_trigger_count;
	s_ai_trigger *ai_triggers;
	byte unknown250[0x318 - 0x250];

	/* The map can override the default weights and distances used to choose a spawn point. */
	long spawn_settings_count;
	s_spawn_influence_settings *spawn_settings;
	byte unknown320[4];
	long sound_playback_tag_index;
	long crate_placement_count;
	s_scenario_crate_view *crate_placements;
	long crate_palette_count;
	s_scenario_palette_entry *crate_palette;
	byte unknown338[4];
	long lighting_parameters_index;  /* or NONE, for those of the globals tag */
	long fog_entry_count;
	s_fog_entry *fog_entries;
	long planar_fog_count;
	s_planar_fog_entry *planar_fogs;
	long flock_count;
	s_scenario_flock *flocks;
	byte unknown358[4];
	long subtitle_strings_index;
	byte unknown360[8];
	long creature_placement_count;
	byte *creature_placements;  /* The creature type supplies the stride in creature_object_type.cpp. */
	long creature_palette_count;
	s_scenario_palette_entry *creature_palette;
	/* The tags of the models that placement_tables in the BSP repeats. Each batch there names one by index. */
	long placement_definition_count;
	s_tag_reference const *placement_definitions;
	long bsp_transition_volume_count;
	s_bsp_transition_volume_reference *bsp_transition_volumes;
	byte unknown388[0x3a4 - 0x388];
	long territory_string_list_index;
	byte unknown3a8[0x3b0 - 0x3a8];
	long ai_dialogue_globals_count;
	s_tag_reference *dialogue_tag_references;
	byte unknown3b8[0x3bc - 0x3b8];
	long objectives_string_list_index;  /* the texts of the mission's objectives, or NONE */
	long interpolator_count;  /* of the values that change over time (scenario_value_interpolation.h) */
	s_scenario_interpolator *interpolators;
	byte unknown3c8[0x3d0 - 0x3c8];
	/* Effects over the whole picture, such as blur, that the map's scripts fade in and out (screen_effects.h). */
	long screen_effect_count;
	s_scenario_screen_effect *screen_effects;
};
CHECK_SIZE(s_loaded_scenario, 0x3d8);
CHECK_OFFSET(s_loaded_scenario, ai_scene_count, 0x170);
CHECK_OFFSET(s_loaded_scenario, ai_scenes, 0x174);
CHECK_OFFSET(s_loaded_scenario, ai_trigger_count, 0x248);
CHECK_OFFSET(s_loaded_scenario, ai_triggers, 0x24c);
CHECK_OFFSET(s_loaded_scenario, starting_weapon_rule_count, 0x128);
CHECK_OFFSET(s_loaded_scenario, starting_weapon_rules, 0x12c);
CHECK_OFFSET(s_loaded_scenario, seat_filters, 0x22c);
CHECK_OFFSET(s_loaded_scenario, kill_volume_count, 0x230);
CHECK_OFFSET(s_loaded_scenario, kill_volume_triggers, 0x234);
CHECK_OFFSET(s_loaded_scenario, sky_count, 0x8);
CHECK_OFFSET(s_loaded_scenario, type, 0x10);
CHECK_OFFSET(s_loaded_scenario, flags, 0x12);
CHECK_OFFSET(s_loaded_scenario, north_angle, 0x1c);
CHECK_OFFSET(s_loaded_scenario, object_name_count, 0x48);
CHECK_OFFSET(s_loaded_scenario, object_names, 0x4c);
CHECK_OFFSET(s_loaded_scenario, scenery_placement_count, 0x50);
CHECK_OFFSET(s_loaded_scenario, scenery_placements, 0x54);
CHECK_OFFSET(s_loaded_scenario, scenery_palette_count, 0x58);
CHECK_OFFSET(s_loaded_scenario, scenery_palette, 0x5c);
CHECK_OFFSET(s_loaded_scenario, biped_placement_count, 0x60);
CHECK_OFFSET(s_loaded_scenario, biped_placements, 0x64);
CHECK_OFFSET(s_loaded_scenario, biped_palette_count, 0x68);
CHECK_OFFSET(s_loaded_scenario, biped_palette, 0x6c);
CHECK_OFFSET(s_loaded_scenario, vehicle_placement_count, 0x70);
CHECK_OFFSET(s_loaded_scenario, vehicle_placements, 0x74);
CHECK_OFFSET(s_loaded_scenario, vehicle_palette_count, 0x78);
CHECK_OFFSET(s_loaded_scenario, vehicle_palette, 0x7c);
CHECK_OFFSET(s_loaded_scenario, equipment_placement_count, 0x80);
CHECK_OFFSET(s_loaded_scenario, equipment_placements, 0x84);
CHECK_OFFSET(s_loaded_scenario, equipment_palette_count, 0x88);
CHECK_OFFSET(s_loaded_scenario, equipment_palette, 0x8c);
CHECK_OFFSET(s_loaded_scenario, weapon_placement_count, 0x90);
CHECK_OFFSET(s_loaded_scenario, weapon_placements, 0x94);
CHECK_OFFSET(s_loaded_scenario, weapon_palette_count, 0x98);
CHECK_OFFSET(s_loaded_scenario, weapon_palette, 0x9c);
CHECK_OFFSET(s_loaded_scenario, device_group_count, 0xa0);
CHECK_OFFSET(s_loaded_scenario, device_groups, 0xa4);
CHECK_OFFSET(s_loaded_scenario, machine_placement_count, 0xa8);
CHECK_OFFSET(s_loaded_scenario, machine_placements, 0xac);
CHECK_OFFSET(s_loaded_scenario, machine_palette_count, 0xb0);
CHECK_OFFSET(s_loaded_scenario, machine_palette, 0xb4);
CHECK_OFFSET(s_loaded_scenario, control_placement_count, 0xb8);
CHECK_OFFSET(s_loaded_scenario, control_placements, 0xbc);
CHECK_OFFSET(s_loaded_scenario, control_palette_count, 0xc0);
CHECK_OFFSET(s_loaded_scenario, control_palette, 0xc4);
CHECK_OFFSET(s_loaded_scenario, light_fixture_placement_count, 0xc8);
CHECK_OFFSET(s_loaded_scenario, light_fixture_placements, 0xcc);
CHECK_OFFSET(s_loaded_scenario, light_fixture_palette_count, 0xd0);
CHECK_OFFSET(s_loaded_scenario, light_fixture_palette, 0xd4);
CHECK_OFFSET(s_loaded_scenario, sound_scenery_placement_count, 0xd8);
CHECK_OFFSET(s_loaded_scenario, sound_scenery_placements, 0xdc);
CHECK_OFFSET(s_loaded_scenario, sound_scenery_palette_count, 0xe0);
CHECK_OFFSET(s_loaded_scenario, sound_scenery_palette, 0xe4);
CHECK_OFFSET(s_loaded_scenario, light_placement_count, 0xe8);
CHECK_OFFSET(s_loaded_scenario, starting_profile_count, 0xf8);
CHECK_OFFSET(s_loaded_scenario, starting_profiles, 0xfc);
CHECK_OFFSET(s_loaded_scenario, starting_locations, 0x104);
CHECK_OFFSET(s_loaded_scenario, bsp_transition_volume_count, 0x380);
CHECK_OFFSET(s_loaded_scenario, bsp_transition_volumes, 0x384);
CHECK_OFFSET(s_loaded_scenario, territory_string_list_index, 0x3a4);
CHECK_OFFSET(s_loaded_scenario, objectives_string_list_index, 0x3bc);
CHECK_OFFSET(s_loaded_scenario, trigger_volume_entries, 0x10c);
CHECK_OFFSET(s_loaded_scenario, trigger_volumes, 0x10c);
CHECK_OFFSET(s_loaded_scenario, recorded_animation_count, 0x110);
CHECK_OFFSET(s_loaded_scenario, unit_recordings, 0x114);
CHECK_OFFSET(s_loaded_scenario, marker_count, 0x118);
CHECK_OFFSET(s_loaded_scenario, marker_entries, 0x11c);
CHECK_OFFSET(s_loaded_scenario, netgame_equipment_count, 0x120);
CHECK_OFFSET(s_loaded_scenario, netgame_equipment_data, 0x124);
CHECK_OFFSET(s_loaded_scenario, netgame_equipment, 0x124);
CHECK_OFFSET(s_loaded_scenario, bsp_switch_trigger_count, 0x130);
CHECK_OFFSET(s_loaded_scenario, bsp_switch_triggers, 0x134);
CHECK_OFFSET(s_loaded_scenario, decal_palette, 0x144);
CHECK_OFFSET(s_loaded_scenario, style_count, 0x150);
CHECK_OFFSET(s_loaded_scenario, styles, 0x154);
CHECK_OFFSET(s_loaded_scenario, group_count, 0x158);
CHECK_OFFSET(s_loaded_scenario, squad_groups, 0x15c);
CHECK_OFFSET(s_loaded_scenario, groups, 0x15c);
CHECK_OFFSET(s_loaded_scenario, squad_count, 0x160);
CHECK_OFFSET(s_loaded_scenario, squad_bytes, 0x164);
CHECK_OFFSET(s_loaded_scenario, squads, 0x164);
CHECK_OFFSET(s_loaded_scenario, squad_tree, 0x164);
CHECK_OFFSET(s_loaded_scenario, zone_count, 0x168);
CHECK_OFFSET(s_loaded_scenario, zones, 0x16c);
CHECK_OFFSET(s_loaded_scenario, candidate_zones, 0x16c);
CHECK_OFFSET(s_loaded_scenario, character_count, 0x178);
CHECK_OFFSET(s_loaded_scenario, characters, 0x17c);
CHECK_OFFSET(s_loaded_scenario, character_references, 0x17c);
CHECK_OFFSET(s_loaded_scenario, recording_name_count, 0x198);
CHECK_OFFSET(s_loaded_scenario, recording_names, 0x19c);
CHECK_OFFSET(s_loaded_scenario, script_literal_data, 0x1b4);
CHECK_OFFSET(s_loaded_scenario, scripting_data, 0x1dc);
CHECK_OFFSET(s_loaded_scenario, expression_nodes, 0x23c);
CHECK_OFFSET(s_loaded_scenario, script_count, 0x1b8);
CHECK_OFFSET(s_loaded_scenario, scripts, 0x1bc);
CHECK_OFFSET(s_loaded_scenario, script_data, 0x1bc);
CHECK_OFFSET(s_loaded_scenario, global_count, 0x1c0);
CHECK_OFFSET(s_loaded_scenario, global_data, 0x1c4);
CHECK_OFFSET(s_loaded_scenario, globals, 0x1c4);
CHECK_OFFSET(s_loaded_scenario, string_binding_skip_block_count, 0x1d0);
CHECK_OFFSET(s_loaded_scenario, cutscene_flags, 0x1e4);
CHECK_OFFSET(s_loaded_scenario, camera_points, 0x1ec);
CHECK_OFFSET(s_loaded_scenario, hud_messages_tag_index, 0x20c);
CHECK_OFFSET(s_loaded_scenario, cutscene_titles, 0x1f4);
CHECK_OFFSET(s_loaded_scenario, title_strings_index, 0x204);
CHECK_OFFSET(s_loaded_scenario, structure_count, 0x210);
CHECK_OFFSET(s_loaded_scenario, structure_references, 0x214);
CHECK_OFFSET(s_loaded_scenario, structures, 0x214);
CHECK_OFFSET(s_loaded_scenario, order_count, 0x240);
CHECK_OFFSET(s_loaded_scenario, order_data, 0x244);
CHECK_OFFSET(s_loaded_scenario, orders, 0x244);
CHECK_OFFSET(s_loaded_scenario, spawn_settings_count, 0x318);
CHECK_OFFSET(s_loaded_scenario, spawn_settings, 0x31c);
CHECK_OFFSET(s_loaded_scenario, sound_playback_tag_index, 0x324);
CHECK_OFFSET(s_loaded_scenario, crate_placement_count, 0x328);
CHECK_OFFSET(s_loaded_scenario, crate_placements, 0x32c);
CHECK_OFFSET(s_loaded_scenario, crate_palette_count, 0x330);
CHECK_OFFSET(s_loaded_scenario, crate_palette, 0x334);
CHECK_OFFSET(s_loaded_scenario, lighting_parameters_index, 0x33c);
CHECK_OFFSET(s_loaded_scenario, flock_count, 0x350);
CHECK_OFFSET(s_loaded_scenario, flocks, 0x354);
CHECK_OFFSET(s_loaded_scenario, subtitle_strings_index, 0x35c);
CHECK_OFFSET(s_loaded_scenario, creature_placement_count, 0x368);
CHECK_OFFSET(s_loaded_scenario, creature_placements, 0x36c);
CHECK_OFFSET(s_loaded_scenario, creature_palette_count, 0x370);
CHECK_OFFSET(s_loaded_scenario, creature_palette, 0x374);
CHECK_OFFSET(s_loaded_scenario, placement_definition_count, 0x378);
CHECK_OFFSET(s_loaded_scenario, placement_definitions, 0x37c);
CHECK_OFFSET(s_loaded_scenario, ai_dialogue_globals_count, 0x3b0);
CHECK_OFFSET(s_loaded_scenario, dialogue_tag_references, 0x3b4);
CHECK_OFFSET(s_loaded_scenario, interpolator_count, 0x3c0);
CHECK_OFFSET(s_loaded_scenario, interpolators, 0x3c4);
CHECK_OFFSET(s_loaded_scenario, screen_effect_count, 0x3d0);
CHECK_OFFSET(s_loaded_scenario, screen_effects, 0x3d4);

/* Collision material. The global material index is at 0x08 in a BSP and 0x10 in a model.
   Only the BSP entry supplies the shader and scroll axes. */
struct s_collision_material_entry
{
	byte unknown00[8];
	short bsp_material_index;
	short scroll_axes_index;  /* NONE for no scroll axes. The shader sets the speeds. */
	byte unknown0c[4];
	union
	{
		short tag_material_index;
		long shader_tag_index;
	};
};

enum { k_baked_lighting_bytes = 0x54 };

/* Baked lighting for a placed object in the structure BSP. object_match_baked_lighting matches
   the object type, placement source and placement ID. Only _placement_source_with_origin_bsp
   (zero) also requires the BSP where the object began to match. */
struct s_baked_lighting_entry
{
	dword placement_id;
	short origin_bsp_index;
	byte object_type;
	byte placement_source;
	byte lighting[k_baked_lighting_bytes];  /* an s_lighting_record */
};

struct s_sphere_plane_volume;
struct s_water_plane_view;
struct s_material_shader_reference;

struct s_breakable_surface_bounds;
struct s_cluster_decal_placement;
struct s_listener_environment_definition;
struct s_loop_path_sound;
struct s_machine_portal_references;
struct s_pathfinding_data;
struct s_placement_table_view;
struct s_portal_path_list;
struct s_structure_audibility;
struct s_transparent_plane;

struct s_breakable_surface_bounds_block
{
	long count;
	s_breakable_surface_bounds *elements;
};

/* The loaded structure BSP: the geometry of this part of the level, cut into convex pieces by a tree of planes
   (a binary space partition), with its portals, paths, sounds, weather, water, decals, breakable surfaces and
   baked lighting. */
struct s_structure_bsp_tag
{
	byte unknown00[8];
	long checksum;
	byte unknown0c[4];
	s_collision_material_entry *collision_materials;
	byte unknown14[4];
	s_bsp3d *bsp;
	/* Powered hover and flight vehicles outside AI control can be pulled back within
	   the height range and the sphere around flight_center. Zero disables each limit. */
	real flight_height_lower;
	real flight_height_upper;
	byte unknown24[0x2c - 0x24];
	long leaf_count;
	s_structure_leaf *leaves;
	real_bounds bounds[k_structure_axis_count];
	byte unknown4c[0x50 - 0x4c];
	s_structure_triangle_reference *triangle_references;
	byte unknown54[0x58 - 0x54];
	/* For each cluster a row of words with a bit for every cluster that may be seen from it */
	dword *cluster_visibility;
	long portal_count;
	s_structure_portal *portals;
	byte unknown64[4];
	s_bsp_fog_plane *fog_planes;
	byte unknown6c[0x84 - 0x6c];
	long weather_count;
	s_weather_palette_entry *weathers;
	long weather_exclusion_count;
	s_sphere_plane_volume *weather_exclusions;
	byte unknown94[0x9c - 0x94];
	long cluster_count;
	s_level_cluster *clusters;
	byte unknowna4[4];
	s_material_shader_reference *materials;
	long sky_cluster_count;
	short *sky_clusters;  /* for each sky the cluster that its objects are in */
	long scroll_axes_count;
	s_surface_scroll_axes *scroll_axes;
	byte unknownbc[0xc4 - 0xbc];
	long pathfinding_count;  /* Zero for a level without pathfinding data. */
	s_pathfinding_data *pathfinding;
	byte unknowncc[0xd4 - 0xcc];
	long background_sound_count;
	s_loop_path_sound *background_sounds;  /* Indexed by s_level_cluster::sound_index. */
	long sound_environment_count;
	s_listener_environment_definition *sound_environments;
	byte unknowne4[0xe8 - 0xe4];
	byte *cluster_pair_values;	/* Sound distance between two clusters, one byte for each pair. Used when there are no audibility entries. Bit 7 means blocked. */
	byte unknownec[0xf4 - 0xec];
	long decal_count;
	s_cluster_decal_placement *decals;
	byte unknownfc[0x138 - 0xfc];
	long instance_definition_count;
	s_structure_instance_definition *instance_definitions;
	long instance_count;
	s_structure_geometry_instance *instances;
	byte unknown148[0x14c - 0x148];
	s_portal_path_list *sound_paths;  /* Indexed by s_level_cluster::sound_path_index. */
	long environment_path_count;
	s_portal_path_list *environment_paths;
	long transparent_plane_count;
	s_transparent_plane *transparent_planes;
	byte unknown160[0x1c0 - 0x160];
	real flight_radius;
	point3f flight_center;
	byte unknown1d0[0x1e4 - 0x1d0];
	long collision_tree_code;  /* The search tree for the level's fixed collision body. */
	byte unknown1e8[0x1ec - 0x1e8];
	point3f physics_lower;  /* The physics world extends 64 units past these two corners. */
	point3f physics_upper;
	long surface_tree_count;  /* Positive when the level supplies a surface tree. */
	long surface_tree_handle;
	s_breakable_surface_bounds_block breakable_surface_bounds;
	long water_plane_count;
	s_water_plane_view *water_planes;
	byte unknown21c[0x220 - 0x21c];
	s_machine_portal_references *portal_references;
	long audibility_count;
	s_structure_audibility *audibility;
	long baked_lighting_count;
	s_baked_lighting_entry *baked_lighting_entries;
	/* Small models, quads and triangles that the level repeats in many places (placement_table.h).
	   These are not the object placements of the scenario. */
	long placement_table_count;
	s_placement_table_view const *placement_tables;
};

CHECK_SIZE(s_structure_bsp_tag, 0x23c);
CHECK_OFFSET(s_structure_bsp_tag, surface_tree_handle, 0x208);
CHECK_OFFSET(s_structure_bsp_tag, bsp, 0x18);
CHECK_OFFSET(s_structure_bsp_tag, leaf_count, 0x2c);
CHECK_OFFSET(s_structure_bsp_tag, leaves, 0x30);
CHECK_OFFSET(s_structure_bsp_tag, flight_height_lower, 0x1c);
CHECK_OFFSET(s_structure_bsp_tag, bounds, 0x34);
CHECK_OFFSET(s_structure_bsp_tag, triangle_references, 0x50);
CHECK_OFFSET(s_structure_bsp_tag, cluster_visibility, 0x58);
CHECK_OFFSET(s_structure_bsp_tag, scroll_axes_count, 0xb4);
CHECK_OFFSET(s_structure_bsp_tag, portal_count, 0x5c);
CHECK_OFFSET(s_structure_bsp_tag, portals, 0x60);
CHECK_OFFSET(s_structure_bsp_tag, fog_planes, 0x68);
CHECK_OFFSET(s_structure_bsp_tag, weathers, 0x88);
CHECK_OFFSET(s_structure_bsp_tag, weather_exclusion_count, 0x8c);
CHECK_OFFSET(s_structure_bsp_tag, weather_exclusions, 0x90);
CHECK_OFFSET(s_structure_bsp_tag, clusters, 0xa0);
CHECK_OFFSET(s_structure_bsp_tag, materials, 0xa8);
CHECK_OFFSET(s_structure_bsp_tag, sky_clusters, 0xb0);
CHECK_OFFSET(s_structure_bsp_tag, pathfinding_count, 0xc4);
CHECK_OFFSET(s_structure_bsp_tag, pathfinding, 0xc8);
CHECK_OFFSET(s_structure_bsp_tag, background_sounds, 0xd8);
CHECK_OFFSET(s_structure_bsp_tag, sound_environments, 0xe0);
CHECK_OFFSET(s_structure_bsp_tag, cluster_pair_values, 0xe8);
CHECK_OFFSET(s_structure_bsp_tag, decals, 0xf8);
CHECK_OFFSET(s_structure_bsp_tag, instance_definition_count, 0x138);
CHECK_OFFSET(s_structure_bsp_tag, instance_definitions, 0x13c);
CHECK_OFFSET(s_structure_bsp_tag, instances, 0x144);
CHECK_OFFSET(s_structure_bsp_tag, sound_paths, 0x14c);
CHECK_OFFSET(s_structure_bsp_tag, environment_paths, 0x154);
CHECK_OFFSET(s_structure_bsp_tag, transparent_planes, 0x15c);
CHECK_OFFSET(s_structure_bsp_tag, flight_radius, 0x1c0);
CHECK_OFFSET(s_structure_bsp_tag, collision_tree_code, 0x1e4);
CHECK_OFFSET(s_structure_bsp_tag, physics_lower, 0x1ec);
CHECK_OFFSET(s_structure_bsp_tag, breakable_surface_bounds, 0x20c);
CHECK_OFFSET(s_structure_bsp_tag, water_plane_count, 0x214);
CHECK_OFFSET(s_structure_bsp_tag, portal_references, 0x220);
CHECK_OFFSET(s_structure_bsp_tag, audibility, 0x228);
CHECK_OFFSET(s_structure_bsp_tag, placement_tables, 0x238);
CHECK_OFFSET(s_structure_bsp_tag, checksum, 8);

struct s_level_lightmap;

/* The loaded structure's lightmap, the light baked into the surfaces of the level. The palettes load from every
   entry of lighting. All other code reads just the first. */
struct s_lightmap_tag_view
{
	byte unknown00[0x34];
	real sample_cycle_length;  /* Seconds per lighting cycle. A nonpositive value disables cycling. */
	byte unknown38[0x80 - 0x38];
	long count;
	s_level_lightmap *lighting;
};

CHECK_SIZE(s_lightmap_tag_view, 0x88);
CHECK_OFFSET(s_lightmap_tag_view, sample_cycle_length, 0x34);
CHECK_OFFSET(s_lightmap_tag_view, count, 0x80);
CHECK_OFFSET(s_lightmap_tag_view, lighting, 0x84);

/* The HUD reserves space above the message queue for display_ticks plus fade_ticks.
   The draw code replaces the calculated fade with the player's HUD opacity. */
struct s_hud_timed_message_definition
{
	dword color;
	byte unknown04[0x1c - 0x4];
	short display_ticks;
	short fade_ticks;
};

/* HUD warning icon and optional sound. The HUD uses the sequence's first bitmap
   and first sprite bounds, or the first bitmap for index zero without sequences. */
struct s_hud_warning_icon_definition
{
	byte unknown00[0x4];
	long bitmap_tag_index;
	byte unknown08[0x4];
	long shader_tag_index;
	short sequence_index;
	byte unknown12[0x6];
	long sound_tag_index;  /* NONE for a silent warning. */
};
CHECK_SIZE(s_hud_warning_icon_definition, 0x1c);
CHECK_OFFSET(s_hud_warning_icon_definition, bitmap_tag_index, 0x4);
CHECK_OFFSET(s_hud_warning_icon_definition, shader_tag_index, 0xc);
CHECK_OFFSET(s_hud_warning_icon_definition, sequence_index, 0x10);
CHECK_OFFSET(s_hud_warning_icon_definition, sound_tag_index, 0x18);

struct s_hud_marker_label_definition;
struct s_hud_marker_icon_definition;
struct s_interface_sound_entry;

/* Sounds the HUD can play for interface events on this map. */
struct s_interface_sound_block
{
	long count;
	s_interface_sound_entry const *entries;
};
CHECK_SIZE(s_interface_sound_block, 0x8);
CHECK_OFFSET(s_interface_sound_block, count, 0x0);
CHECK_OFFSET(s_interface_sound_block, entries, 0x4);

/* Each HUD style uses four textures for the panel behind a hint. */
struct s_hint_panel_bitmaps
{
	s_tag_reference diagonal;
	s_tag_reference edge;
	s_tag_reference corner;
	s_tag_reference center;
};
CHECK_SIZE(s_hint_panel_bitmaps, 0x20);
CHECK_OFFSET(s_hint_panel_bitmaps, diagonal, 0);
CHECK_OFFSET(s_hint_panel_bitmaps, edge, 8);
CHECK_OFFSET(s_hint_panel_bitmaps, corner, 0x10);
CHECK_OFFSET(s_hint_panel_bitmaps, center, 0x18);

/* The map's HUD globals supply message timing and colors, the motion sensor settings,
   waypoint art, warning icons, sounds and hint panels. */
struct s_hud_globals_definition
{
	enum { k_title_bound_count = 4 };

	byte unknown00[0x58];
	real display_time;  /* Seconds before a message starts fading. */
	real fade_time;  /* Seconds spent fading. */
	byte unknown60[0x80 - 0x60];
	real line_spacing;  /* Multiple of message height. */
	byte unknown84[0xa4 - 0x84];
	dword message_color;
	dword alternate_tutorial_color;
	byte unknownac[0xb6 - 0xac];
	byte tutorial_color_flags;  /* Bit 0 selects an alternate color for unhighlighted tutorial text.
	   The player's marker color overrides it. */
	byte unknownb7[0xcc - 0xb7];
	s_hud_timed_message_definition timed_message;
	byte unknownec[0x120 - 0xec];
	long scripted_waypoint_tag_index;  /* NONE hides all scripted waypoints. */
	byte unknown124[0x290 - 0x124];
	real motion_sensor_range;  /* World units. */
	real motion_sensor_minimum_speed;  /* World units per second. */
	byte unknown298[0x29c - 0x298];
	short default_title_bounds[k_title_bound_count];  /* For cutscene titles without bounds. */
	byte unknown2a4[0x3fc - 0x2a4];

	long string_list;  /* Tag index of the HUD strings. */
	long warning_icon_count;
	s_hud_warning_icon_definition *warning_icons;
	long label_count;
	s_hud_marker_label_definition *labels;
	long image_count;
	s_hud_marker_icon_definition *images;
	s_interface_sound_block sounds;
	long hint_count;
	struct s_player_hint_definition *hints;  /* Indexed by e_player_hint. */
	byte unknown428[4];
	long prompt_sound;
	byte unknown430[4];
	long alternate_prompt_sound;
	long boot_betrayer_prompt;
	long betrayal_message;
	byte unknown440[4];
	long hint_shader_index;
	s_hint_panel_bitmaps hint_panel;
	s_hint_panel_bitmaps alternate_hint_panel;
};
CHECK_SIZE(s_hud_globals_definition, 0x488);
CHECK_OFFSET(s_hud_globals_definition, message_color, 0xa4);
CHECK_OFFSET(s_hud_globals_definition, scripted_waypoint_tag_index, 0x120);
CHECK_OFFSET(s_hud_globals_definition, default_title_bounds, 0x29c);
CHECK_OFFSET(s_hud_globals_definition, string_list, 0x3fc);
CHECK_OFFSET(s_hud_globals_definition, warning_icon_count, 0x400);
CHECK_OFFSET(s_hud_globals_definition, warning_icons, 0x404);
CHECK_OFFSET(s_hud_globals_definition, label_count, 0x408);
CHECK_OFFSET(s_hud_globals_definition, labels, 0x40c);
CHECK_OFFSET(s_hud_globals_definition, image_count, 0x410);
CHECK_OFFSET(s_hud_globals_definition, images, 0x414);
CHECK_OFFSET(s_hud_globals_definition, sounds, 0x418);
CHECK_OFFSET(s_hud_globals_definition, hint_count, 0x420);
CHECK_OFFSET(s_hud_globals_definition, hints, 0x424);
CHECK_OFFSET(s_hud_globals_definition, prompt_sound, 0x42c);
CHECK_OFFSET(s_hud_globals_definition, alternate_prompt_sound, 0x434);
CHECK_OFFSET(s_hud_globals_definition, boot_betrayer_prompt, 0x438);
CHECK_OFFSET(s_hud_globals_definition, betrayal_message, 0x43c);
CHECK_OFFSET(s_hud_globals_definition, hint_shader_index, 0x444);
CHECK_OFFSET(s_hud_globals_definition, hint_panel, 0x448);
CHECK_OFFSET(s_hud_globals_definition, alternate_hint_panel, 0x468);

/* The text renderer uses these settings for the next string. */
struct s_draw_string_globals
{
	enum { k_maximum_tab_stops = 16 };

	long font;  /* Place in g_font_index_table (font_loading.h). */
	dword flags;  /* Bit 0 enables wrapping. After the first glyph, reaching or crossing the edge
	   wraps at the last break or, without one, after the glyph. */
	long style;  /* The layout code saves it but does not use it to place glyphs. */
	long justification;  /* e_text_justification (text_layout.h). */
	color4f color;
	bool shadow;
	byte unknown21[3];
	color4f drop_shadow_tint;
	/* The callback adjusts the four vertices of a glyph and returns true to let the renderer draw it.
	   hud_prompt_on_quad_draw reads vertex_proc_parameter as the bits of a real flash strength. */
	bool (__stdcall *vertex_proc)(real *vertices, long flash_bits);
	long vertex_proc_parameter;
	short tab_stop_count;
	short tab_stops[k_maximum_tab_stops];  /* Horizontal positions in pixels. */
	short first_line_indent;
	short hanging_indent;
	short unknown62;
};

enum { k_impulse_sound_slot_count = 16 };

/* Tracks a one-shot sound and any unit animated to it. The slot chooses the recording
   for a single pitch range. Otherwise playback chooses it. */
struct s_impulse_sound_slot
{
	long tag_index;
	long start_time;  /* Game tick when the slot is reserved. */
	long unit_or_sound_index;  /* The unit while tracks_unit_animation is set, otherwise the playing sound or NONE. */
	s_sound_permutation_choice permutation;
	bool tracks_unit_animation;
	byte unknown0f;
};
CHECK_SIZE(s_impulse_sound_slot, 0x10);
CHECK_OFFSET(s_impulse_sound_slot, tracks_unit_animation, 0xe);

/* The stored value for a door's full sound obstruction (1.0). */
#define k_portal_obstruction_range 65535.0f

/* The saved game keeps each listener's ambient sound, door obstruction and the sound driver settings. */
struct s_looping_sound_globals
{
	enum
	{
		k_ambient_indices_per_listener = 2,
		k_machine_portal_reference_count = 0x80,
		k_sound_driver_gain_count = 4
	};

	long indices[k_local_player_limit * k_ambient_indices_per_listener];  /* Detail loop and environment tag. */
	long latest_sound_end_time;  /* Latest expected end tick plus 10 for sounds that start with both
	   shares_object_voice and extends_sound_end_times set on their class. */
	long ducking_end_time;  /* Last tick of reduced volume unless cutscene ambience takes precedence. */
	/* How much a door blocks sound, from 0 to 65535, by portal reference: a place in the list of the portals that
	   doors open and close (s_machine_portal_references). */
	word portal_obstructions[k_machine_portal_reference_count];
	s_impulse_sound_slot slots[k_impulse_sound_slot_count];
	real gains[k_sound_driver_gain_count];  /* First four values of s_sound_driver_volumes. */
	long filter_frequency;  /* Cutoff in hertz. */
	real filter_gain;
	bool allows_cutscene_loop_details;
	bool skip_environment_refresh;  /* Cleared after loading a saved game. */
	byte unknown242[2];
};

/* Movie playback shares one memory block between the decoder and the frame texture.
   Decoder allocations grow from the start and the texture takes space from the end. */
struct s_bink_globals
{
	byte initialized;
	byte has_vblank_override;
	byte needs_frame_decode;
	/* Only movies allowed during a map copy wait for this permission. The movie must also be skippable. */
	byte loader_allows_skip;
	byte finished;
	byte unknown05[3];
	dword flags;  /* k_movie_flag_ bits (movie_player.h). */
	void *movie;  /* Null when closed. */
	short width;  /* Frame dimensions in pixels. */
	short height;
	dword copy_flags;  /* The pixel format that the decoder writes, a _bink_copy_format_ value. */
	struct D3DTexture *texture;
	byte texture_header[0x30 - 0x1c];  /* Filled by bink_create_frame_texture. */
	byte unknown30[0x3c - 0x30];
	byte material[0xd4 - 0x3c];  /* An s_interface_quad_request for drawing the frame. */
	byte *permanent_memory;
	long permanent_memory_used;  /* Bytes reserved, including slack. The next allocation resets the count
	   if all decoder buffers are free. */
	long permanent_memory_size;  /* Bytes available to the decoder, including those already used. */
};
CHECK_SIZE(s_bink_globals, 0xe0);
CHECK_OFFSET(s_bink_globals, loader_allows_skip, 3);

/* Distances in world units from the camera to the near and far clipping planes. */
struct s_range
{
	real lo;
	real hi;
};

/* The view the observer computes for one local user. Its first fields form an s_view_setup
   (camera_observer_motion.h). */
struct s_camera_observer_view
{
	point3f position;
	byte location[0x14 - 0x0c];  /* an s_location (object_queries.h) */
	vector3f velocity;  /* World units per second. */
	vector3f forward;
	vector3f up;
	real field_of_view;  /* Horizontal angle in radians. */
	real aspect;
	real screen_shift_x;  /* Both shifts are fractions of half the view height. */
	real screen_shift_y;
	/* This measures the screen shift one unit ahead of the camera, with projection depth clamped. */
	real deviation;
	real vertical_field_of_view;  /* Radians. */
	real field_of_view_ratio;  /* Field of view divided by the default angle. */
	/* The finished s_view_setup ends here. The blended channels can still be relative
	   to a followed object. This view ends partway through its matrix. */
	struct
	{
		point3f position;
		vector3f offset;
		real screen_shift_x, screen_shift_y;
		real distance;
		real field_of_view;
		vector3f forward, up;
	} current;
	struct
	{
		real scale;
		real forward[2];
	} object_matrix;
};
CHECK_SIZE(s_camera_observer_view, 0xa0);
CHECK_OFFSET(s_camera_observer_view, current, 0x54);
CHECK_OFFSET(s_camera_observer_view, object_matrix, 0x94);
CHECK_OFFSET(s_camera_observer_view, forward, 0x20);
CHECK_OFFSET(s_camera_observer_view, deviation, 0x48);

/* One local user's observer, the part of the game that moves the camera to where the camera mode wants it. Of
   the blend towards the next view this record shows just the channels at the end of s_camera_observer_view.
   s_camera_observer in resource_requests.cpp names the command fields and s_camera_observer_motion in
   camera_observer_motion.cpp tracks the blend. */
struct s_camera_observer_state_view
{
	byte command_and_flags[0xb8];
	s_camera_observer_view view;
	byte observer_motion_tail[0x358 - 0x158];  /* Rest of the object matrix, blend curves and end signature. */
};

/* Each local camera keeps its flash, kick and shake. Damage indicators fade in about a quarter second. */
struct s_player_camera_effects
{
	vector3f kick_direction;
	vector3f kick_side_offset;
	s_screen_flash_request flash;
	s_camera_kick_settings kick;
	s_camera_shake_settings shake;
	/* A second shake that rides on the first one. Its distance and angle fade over extra_shake_ticks. Its motor
	   levels hold until the end. Nothing in the game starts one. */
	real extra_shake_left_motor;
	real extra_shake_right_motor;
	real extra_shake_distance;
	real extra_shake_angle;
	short extra_shake_ticks;
	short flash_ticks;
	short kick_ticks;
	short shake_ticks;
	byte damage_indicators[k_damage_indicator_count];  /* Brightness from 0 to 255. */
	union
	{
		byte flags;
		struct
		{
			byte has_new_flash : 1;
			byte has_new_kick : 1;
			byte has_new_shake : 1;
		};
	};
	byte damage_direction_intensity;
	byte unknown8a[2];
	/* Offset from the player's head to the last known damage source in view coordinates. */
	real damage_direction_side;
	real damage_direction_up;
	real damage_direction_forward;
	real shake_priority;  /* Scales the shake strength after the new shake flag clears. */
	real kick_priority;  /* Scales the kick strength after the new kick flag clears. */
};

CHECK_OFFSET(s_player_camera_effects, extra_shake_left_motor, 0x6c);
CHECK_OFFSET(s_player_camera_effects, extra_shake_right_motor, 0x70);

enum { k_camera_shake_axis_count = 3 };

/* s_camera_effects_globals::shake_flags */
enum
{
	_camera_shake_active_bit = 0,
	_camera_shake_fading_out_bit = 1,
	k_camera_shake_active_flag = 1 << _camera_shake_active_bit,
	k_camera_shake_fading_out_flag = 1 << _camera_shake_fading_out_bit
};

/* The game keeps one screen fade and one scripted shake for all views, plus the effects on each player. */
struct s_camera_effects_globals
{
	long screen_fade_start_time;  /* Game tick. */
	short screen_fade_ticks;  /* How long the fade takes, or NONE without a screen fade. */
	bool screen_fade_holds_color;  /* True to fade to the color and hold it, false to fade from it. */
	byte unknown07;
	/* The scripted shake: from here to shake_flags. */
	point3f shake_distance;  /* Translation in world units. */
	real shake_angles[k_camera_shake_axis_count];  /* Yaw, pitch and roll in radians. */
	long shake_strength;  /* Bit pattern of a real. */
	short shake_fade_ticks_left;  /* Ticks left in the fade. At zero the shake uses full strength.
	   The next update ends a shake that is fading out. */
	short shake_fade_duration_ticks;
	union
	{
		dword shake_flags;
		struct
		{
			dword is_shake_active : 1;
			dword is_shake_fading_out : 1;
			dword : 30;
		};
	};
	long initialization_tick;
	s_player_camera_effects slots[k_local_player_limit];
};

enum { k_rumble_effect_slot_count = 8 };

/* One damage response playing on a controller. Both indices are NONE in a free slot. */
struct s_active_rumble_effect
{
	long definition_index;  /* Damage tag. */
	long effect_index;  /* Response within that tag. */
	real scale;
};

/* A local player's damage effects and steady motor levels. A new effect replaces the oldest slot. */
struct s_player_rumble_state
{
	s_active_rumble_effect items[k_rumble_effect_slot_count];
	real timers[k_rumble_effect_slot_count];  /* Seconds elapsed. Empty slots age too. */
	real base_left_motor;
	real base_right_motor;
};

/* The game combines each local player's rumble with the shake that all controllers share. */
struct s_rumble_globals
{
	s_player_rumble_state entries[k_local_player_limit];
	real shake_left_motor;
	real shake_right_motor;
	real shake_scale;
};

/* The start of a controller slot. See s_player_slot_view in player_slots.h for the full profile. */
struct s_player_slot_head
{
	dword connected : 1;
	dword first_memory_unit : 1;
	dword second_memory_unit : 1;
	dword can_talk : 1;
	dword signed_in : 1;
	dword live : 1;
	dword profile_unsaved : 1;
	dword : 1;
	/* Includes the session user index or NONE, the local or online ID and the start of the profile. */
	byte session_user_and_profile_data[0x114 - 0x4];
	struct
	{
		dword invert_look : 1;
		dword vibration_disabled : 1;
		dword : 1;
		dword recenter_pitch : 1;
	} settings;
	byte profile_and_sign_in_state[0x470 - 0x118];
};

/* The second base of a player slot starts at the online user. The flags follow the user ID. */
struct s_player_slot_flags
{
	byte user_id[sizeof(unsigned __int64)];
	byte flags;  /* Low byte of dwUserFlags in XUID. Bits 0 and 1 number a guest. */
};

/* The menu keeps one slot per controller. s_player_slot_view in player_slots.h names the
   account and clan records that follow the profile without exposing their types here. */
struct s_player_slot : s_player_slot_head, s_player_slot_flags
{
	byte account_clan_and_presence[0xc70 - 0x479];
};

/* An input event sent by a controller to the window manager. It adds an amount after the three fields
   the menus read as s_widget_event. */
struct s_controller_event
{
	long type;
	long controller_index;
	long param;  /* Button or source of a directional input. */
	short amount;  /* 0xff for a button press, NONE for a direction. */
};
CHECK_SIZE(s_controller_event, 0x10);

enum { k_controller_event_capacity = 4, k_menu_event_button_amount = 0xff };

/* The menus keep controller slots, an event queue and reconnect requests in one block. */
struct s_player_slots_storage
{
	s_player_slot slots[k_maximum_gamepads];
	s_controller_event events[k_controller_event_capacity];  /* Each update dispatches one queued event even if fresh input is blocked. */
	bool reconnect[k_maximum_gamepads];  /* Prompt the player to plug this controller back in. */
	bool menu_input_blocked;
};
CHECK_SIZE(s_player_slots_storage, 0x3208);

/* Scripts test and suppress player actions with the same bit assignments. */
struct s_player_control_flags
{
	dword has_requested_interaction : 1;
	dword has_requested_jump : 1;
	dword has_confirmed : 1;
	dword has_cancelled : 1;
	dword has_trigger_input : 1;
	dword has_requested_grenade : 1;
	dword has_requested_melee : 1;
	dword has_requested_weapon_switch : 1;
	dword has_requested_grenade_switch : 1;
	dword has_requested_zoom : 1;
	dword has_looked_up : 1;
	dword has_looked_down : 1;
	dword has_turned_left : 1;
	dword has_turned_right : 1;
	dword has_moved_forward : 1;
	dword has_moved_backward : 1;
	dword has_moved_left : 1;
	dword has_moved_right : 1;
	dword has_pressed_start : 1;
	dword has_pressed_back : 1;
	dword has_requested_flashlight : 1;
	dword forces_upward_look : 1;
	dword forces_downward_look : 1;
	dword was_stick_pushed_up : 1;
	dword was_stick_pushed_down : 1;
	dword : 7;
};

/* The direction a local player looks, in radians. */
struct s_view_angles
{
	real yaw;
	real pitch;
};

/* One player's view, zoom and held buttons. s_player_control_action_state in player_control_gamepad_input.h
   names the individual inputs, targets and timers in the byte arrays. */
struct s_player_control_view
{
	byte unit_and_button_state[0x10];  /* Unit index, action buttons, interaction flags and blocked buttons. */
	union
	{
		struct
		{
			real yaw;
			real pitch;
		};
		s_view_angles angles;
	};
	byte movement_and_weapon_inputs[0x2e - 0x18];  /* Includes the requested grenade type. */
	short desired_zoom_level;  /* or NONE */
	byte recenter_and_carrier_state[0x44 - 0x30];  /* Pitch recentering and the object the player stands on. */
	byte aim_and_interaction_targets[0x78 - 0x44];
	byte look_timing_and_limits[0x88 - 0x78];  /* Time past each stick threshold and the pitch limits. */
	byte is_crouch_held;
	bool is_zoom_held;
	byte zoom_history_and_button_states[0x94 - 0x8a];
};
CHECK_SIZE(s_player_control_view, 0x94);
CHECK_OFFSET(s_player_control_view, recenter_and_carrier_state, 0x30);
CHECK_OFFSET(s_player_control_view, aim_and_interaction_targets, 0x44);
CHECK_OFFSET(s_player_control_view, look_timing_and_limits, 0x78);
CHECK_OFFSET(s_player_control_view, is_crouch_held, 0x88);
CHECK_OFFSET(s_player_control_view, is_zoom_held, 0x89);

/* Local players share these script controls. action_mask records requests and prescribed look directions.
   suppression_mask blocks Use, confirm and cancel. After suppression, input_lock_mask tests the down
   bits for confirm and cancel. Any local player's release clears the corresponding lock.
   Use can unlock while held because the gamepad tick sets its press bit after the test.
   input_lock_mask also blocks turns in selected directions. */
struct s_player_control_globals_view
{
	byte initialized;
	byte unknown01[3];
	union
	{
		dword action_mask;
		s_player_control_flags action_flags;
	};
	union
	{
		dword suppression_mask;
		s_player_control_flags suppression_flags;
	};
	union
	{
		dword input_lock_mask;
		s_player_control_flags input_lock_flags;
	};
	dword look_restrictions;  /* Bit 0 is set while a script keeps players from looking around and zooming. */
	s_player_control_view entries[k_local_player_limit];
};

/* The AI pairs a firing position with its zone or dynamic set, a search zone with its area,
   or an invitation slot with its behavior type. Both indices are NONE in g_firing_position_none. */
struct s_reference
{
	short entry_index;
	short block_or_type;  /* For firing positions, the high bit selects a dynamic set. */
};

/* The AI clears three pairs of indices when a map starts. */
struct s_ai_index_pair
{
	long first_index;
	long second_index;

	/* Sets both indices to NONE. */
	void clear()
	{
		memset(this, NONE, sizeof(*this));
	}
};

/* The AI groups nearby impacts of the same kind. The dispatcher reads this as an s_ai_unit_event. */
struct s_ai_projectile_event
{
	short stimulus_kind;  /* NONE once the search detects expiration. */
	short sound_type;
	short sample_count;  /* Impacts grouped since creation. Only the first second's positions are averaged. */
	byte unknown06[2];
	point3f position;
	long creation_time;  /* Game tick. */
};
CHECK_SIZE(s_ai_projectile_event, 0x18);
CHECK_OFFSET(s_ai_projectile_event, position, 0x8);
CHECK_OFFSET(s_ai_projectile_event, creation_time, 0x14);

enum { k_ai_projectile_event_count = 32 };

/* The AI drops expired entries at the head and stops at the first live match.
   A new event takes the last expired slot found elsewhere or goes at the tail.
   When the tail catches the head, the head entry drops out. */
struct s_ai_projectile_event_history
{
	short head_index;
	short tail_index;
	s_ai_projectile_event events[k_ai_projectile_event_count];
};
CHECK_SIZE(s_ai_projectile_event_history, 0x304);

/* The saved game keeps AI update budgets, projectile alerts and script switches.
   An actor is an AI character. A clump groups actors that share what they know.
   A squad can spawn a substitute in place of its usual character. substitution_balance counts
   random substitutions across all squads minus the sum of their
   original probabilities. Only random draws count. Each draw subtracts whichever has greater
   magnitude from its probability, the squad balance or a third of the global balance. */
struct s_ai_globals
{
	bool enabled;
	bool active;
	bool was_enabled;  /* Detects the first disabled tick for active AI outside distributed clients. */
	union
	{
		byte actor_update_flags[2];
		struct
		{
			byte searched_firing_positions;
			byte unused_update_flag; /* Cleared before each actor update pass, never read. */
		};
	};
	byte unknown05;
	/* Each pass uses the previous pass's longest outstanding waits in ticks as thresholds. */
	short path_wait_threshold;
	short longest_path_wait;
	byte path_update_used;
	byte unknown0b;
	short tracking_wait_threshold;
	short longest_tracking_wait;
	byte tracking_update_used;
	byte unknown11[3];
	long first_unassigned_actor_index;  /* Head of the list of actors without a squad, or NONE. */
	long maximum_clump_wait_count;
	real substitution_balance;
	bool vocalizations_enabled;
	byte unknown21;
	short vocalization_silence_ticks;  /* Time left to suppress speech. */
	/* Map startup sets all six indices to NONE. Nothing reads them. */
	s_ai_index_pair unused_index_pair_a;
	s_ai_index_pair unused_index_pair_b;
	s_ai_index_pair unused_index_pair_c;
	s_ai_projectile_event_history projectile_history;
	bool grenades_enabled;
	byte unit_list_storage[0x364 - 0x341];  /* s_ai_unit_list starts its count one byte in. */
	long last_spawn_selection;  /* This holds the last script selection for spawning, initially NONE. */
	/* Counted requests record non-NONE selections even on failure.
	   ai_spawn_selection records the squad for a valid starting location. */
	short sight_check_cursor;  /* Low half of the last selected actor index, or NONE if checks remain. */
	short awake_actor_count;
	long last_player_shot_time;  /* Game tick, initially NONE. */
	long next_prop_reclaim_time;  /* Game tick after which the AI may reclaim props. */
};

CHECK_SIZE(s_ai_globals, 0x374);
CHECK_OFFSET(s_ai_globals, projectile_history.head_index, 0x3c);
CHECK_OFFSET(s_ai_globals, projectile_history.tail_index, 0x3e);
CHECK_OFFSET(s_ai_globals, projectile_history.events, 0x40);
CHECK_OFFSET(s_ai_globals, actor_update_flags, 0x3);
CHECK_OFFSET(s_ai_globals, unused_update_flag, 0x4);
CHECK_OFFSET(s_ai_globals, searched_firing_positions, 0x3);
CHECK_OFFSET(s_ai_globals, path_wait_threshold, 0x6);
CHECK_OFFSET(s_ai_globals, longest_path_wait, 0x8);
CHECK_OFFSET(s_ai_globals, path_update_used, 0xa);
CHECK_OFFSET(s_ai_globals, tracking_wait_threshold, 0xc);
CHECK_OFFSET(s_ai_globals, longest_tracking_wait, 0xe);
CHECK_OFFSET(s_ai_globals, tracking_update_used, 0x10);
CHECK_OFFSET(s_ai_globals, sight_check_cursor, 0x368);
CHECK_OFFSET(s_ai_globals, maximum_clump_wait_count, 0x18);
CHECK_OFFSET(s_ai_globals, substitution_balance, 0x1c);
CHECK_OFFSET(s_ai_globals, awake_actor_count, 0x36a);

/* The AI reserves a seat for ten seconds after a player exits or five when an actor agrees to yield it.
   The timer runs while the player's center is at least three units outside the vehicle's bounding sphere.
   Entering a vehicle clears the reservation. */
struct s_ai_player
{
	long player_index;  /* NONE in an unused campaign slot. */
	long reserved_vehicle_index;  /* Vehicle holding the seat, or NONE. */
	short reserved_seat_index;
	short seat_reservation_ticks;
	long last_shot_time;  /* Game tick. */
	long last_nonhostile_seat_hit_time;  /* Game tick when the player hit a seated nonhostile unit. */
	long last_nonhostile_seat_hit_parent_index;
	byte previous_airborne_ticks;
	byte overturn_line_requested;
	byte unknown1a[2];
};
CHECK_OFFSET(s_ai_player, last_nonhostile_seat_hit_time, 0x10);
CHECK_OFFSET(s_ai_player, last_nonhostile_seat_hit_parent_index, 0x14);
CHECK_OFFSET(s_ai_player, previous_airborne_ticks, 0x18);
CHECK_OFFSET(s_ai_player, overturn_line_requested, 0x19);
CHECK_SIZE(s_ai_player, 0x1c);

#include "campaign_ai_players.h"

/* The decal system restores these callbacks after a load. delete_proc removes the owning
   group, if any, and clears its entry. busy_proc returns true if the first decal is protected
   or permanent, so the cache must keep the block. */
struct s_decal_vertex_cache_view
{
	byte cache_name[k_page_cache_name_size];
	void (__stdcall *delete_proc)(long index);
	bool (__stdcall *busy_proc)(long index);
	byte page_cache_state[offsetof(s_page_cache_allocator, allocator) -
		offsetof(s_page_cache_allocator, state_proc)];
	c_data_allocator *allocator;
};
CHECK_SIZE(s_decal_vertex_cache_view, sizeof(s_page_cache_allocator));
CHECK_OFFSET(s_decal_vertex_cache_view, page_cache_state, offsetof(s_page_cache_allocator, state_proc));
CHECK_OFFSET(s_decal_vertex_cache_view, allocator, offsetof(s_page_cache_allocator, allocator));

/* The AI restores the hash and comparison functions that find the actor claiming a firing position.
   This prefix of hash_table in fixed_hash_table_layout.h takes firing references as longs.
   compare_proc returns true when the two keys are equal. */
struct s_firing_position_owner_table
{
	byte table_header[0x2c];  /* Name, bucket count, node limit and data size (fixed_hash_table_layout.h). */
	long (__stdcall *hash_proc)(long key);
	bool (__stdcall *compare_proc)(long first_key, long second_key);
	c_data_allocator *allocator;
};

/* Physics returns tagged blocks through slot five. See c_physlib_allocator in physics_allocator.h
   for the signatures of the five preceding slots. */
class c_physlib_block_release_view
{
public:
	virtual void allocate() = 0;
	virtual void release() = 0;
	virtual void allocate_aligned() = 0;
	virtual void release_aligned() = 0;
	virtual void allocate_block() = 0;
	/* Gives the block back to the allocator with its address, byte size and allocation tag.
	   Callers ignore the result. */
	virtual void *release_block(long block, long size, long tag) = 0;
};

/* The network heap calls the library allocator here. Empty slots preserve the order of its virtual methods.
   The library supplies the implementations at run time. */
class c_allocator
{
public:
	/* Releases a network heap block. The game passes NONE for size so the allocator
	   uses the recorded block size. */
	virtual void release(void *block, long size) {}
	/* Checks the block and returns true if it is live.
	   Writes the requested byte count when the caller supplies size_out. */
	virtual bool get_info(void *block, void *size_out) { return false; }
	virtual void unused_slot_2() {}
	virtual void unused_slot_3() {}
	virtual void unused_slot_4() {}
	/* Returns a block of size bytes or null on failure. The game passes zero for both options. */
	virtual void *allocate(long size, long first_option, long second_option) { return 0; }
	virtual void unused_slot_6() {}
	virtual void unused_slot_7() {}
	virtual void unused_slot_8() {}
	virtual void unused_slot_9() {}
	/* Compacts the network heap. The game passes zero before retrying a failed allocation. */
	virtual void compact(long size) {}
	virtual void unused_slot_11() {}
	virtual void unused_slot_12() {}
	/* Disposes of the allocator. Bit zero also frees the allocator itself. */
	virtual void dispose(long flags) {}
};

#define k_allocator_free_storage_flag 1

/* The network heap tracks live blocks and owns the allocator that supplied them. */
struct s_allocator_globals
{
	c_allocator *allocator;
	long count;
	byte unknown08;

	/* Disposes of the allocator and frees its storage if it was constructed. */
	~s_allocator_globals()
	{
		if (allocator)
		{
			allocator->dispose(k_allocator_free_storage_flag);
			allocator = 0;
		}
	}
};

/* The heap of the network code, which network_memory_initialize builds in the block at
   g_network_heap_memory. The pointer is a member of a struct to match the original's code. */
struct s_network_heap_globals
{
	s_allocator_globals *allocator;
};

/* A network slot identifies one breakable surface by its owner and its bit in the intact mask. */
struct s_breakable_surface_slot
{
	long instance_index;  /* NONE for the structure itself. */
	long breakable_index;  /* NONE in an unused slot. */
};

/* The host tries to create one entity per 32-bit group of breakable surfaces.
   Clients temporarily use group numbers as identifiers. Slot bytes start at 0xff.
   The lookup reads that as slot 255, so an unassigned surface selects the last group, group 7. */
struct s_breakable_surface_slot_tables
{
	enum
	{
		k_surface_group_count = 8,
		k_surface_group_size = 32,
		k_surface_slot_count = k_surface_group_count * k_surface_group_size,
		k_instance_breakable_surface_limit = 8
	};

	long assigned_slot_count;  /* Surfaces assigned to slots. */
	long active_group_count;  /* Counts groups assigned a surface even if entity creation fails.
	   Distributed clients reset the count to zero after assigning slots. */
	byte structure_slots[k_surface_slot_count];  /* The slot of each surface of the structure. */
	byte instance_slots[k_structure_instance_limit][k_instance_breakable_surface_limit];  /* The same for the instances. */
	long group_identifiers[k_surface_group_count];  /* Entity or NONE. Clients build with group numbers. */
	s_breakable_surface_slot slot_pairs[k_surface_slot_count];  /* The surface in each slot. */
};

/* Save and load flags are defined in game_state_modules.h. */
typedef void (__stdcall *game_module_proc)(dword flags);

/* Each network module receives the context it registered with the transport. */
typedef void (__stdcall *transport_transition_function)(void *context);

enum { k_transport_transition_limit = 8 };

/* The transport calls each module at startup, shutdown and reset. A null callback skips that transition. */
struct s_transport_globals
{
	bool initialized;
	bool started;
	bool link_up;
	byte unknown03;
	long transition_function_count;
	transport_transition_function initialization_callbacks[k_transport_transition_limit];
	transport_transition_function shutdown_functions[k_transport_transition_limit];
	transport_transition_function reset_functions[k_transport_transition_limit];
	void *contexts[k_transport_transition_limit];
};

enum { k_session_id_bytes = 8 };

/* The lobby remembers its session search, the membership last refreshed and the presence last published. */
struct s_session_lobby_globals
{
	bool is_search_open;
	bool has_cached_membership;
	byte session_id[k_session_id_bytes];
	byte unknown0a[2];
	long membership_version;
	long presence_state;  /* What friends see the player doing, such as _friend_presence_in_menus. */
	short presence_minutes;
	short presence_session_minutes;  /* The lobby always writes zero and never reads it. */
	dword presence_start_time;  /* Window manager time in milliseconds. */
	/* Choosing to leave suppresses the lost session dialog until map initialization or lobby reset. */
	bool leave_was_chosen;
	bool session_booted;  /* The session just left had removed this player. */
	byte unknown1e[0x20 - 0x1e];
};

/* Voice routes use one bit per player. Each local player's proximity mask lists nearby remote players.
   Radio and dead masks list listeners for each talker. Speaker and headset masks list talkers for each listener. */
struct s_voice_player_settings
{
	bool initialized;
	byte unknown01[3];
	long proximity_masks[k_variant_player_limit];
	long radio_recipient_masks[k_variant_player_limit];
	long dead_recipient_masks[k_variant_player_limit];
	long routed_talker_mask;
	long speaker_talker_masks[k_variant_player_limit];
	long headset_talker_masks[k_variant_player_limit];
	long last_radio_time[k_variant_player_limit];  /* Last eligible radio tick for any local listener, even if muted. Cutoff can clear it. */
	long distance_volume;  /* Distance and direction losses in hundredths of a decibel. */
	long directional_volume;
	bool uses_squared_distance_gain;
	byte unknown191[3];
	long talk_start_time[k_variant_player_limit];  /* Both timers count game ticks and read zero when idle. */
	/* Silence clears both. After timeout or death, the start time stays set until both talk buttons are up. */
	long last_talk_time[k_variant_player_limit];
};

/* The voice system keeps its routing tables and volume settings together. */
struct s_voice_routing
{
	bool enabled;
	byte unknown01[3];
	s_voice_player_settings settings;
};

class c_game_engine_interface;
class c_physlib_fixed_memory;
struct s_animation_output;
struct s_object_type_definition;
struct s_simulation_world;
struct s_simulation_world_owner;
struct s_sound_globals;

/* The current game, its clock and the next checkpoint requested by a script. */
extern s_current_game *g_current_game;
extern s_game_time_globals *g_game_time_globals;
extern s_checkpoint_sequence_globals g_checkpoint_sequence_globals;
extern game_module_proc g_game_state_module_callback_table[k_game_state_module_callback_count];

/* The game and its scripts keep deterministic_seed in step across machines.
   Sounds and effects can draw from the separate time-based seed. */
extern s_random_globals *g_random_seeds;
extern vector3f g_random_unit_vector_table[k_random_unit_vector_count];

/* Tags and structure data for the loaded map. */
extern s_tag_instance *g_tag_instances;
extern s_tag_header_globals *g_globals_tag;
extern s_loaded_scenario *g_scenario;
extern short g_scenario_loaded_structure;  /* Structure BSP index in the scenario, or NONE. */
extern s_structure_bsp_tag *g_loaded_level_section;  /* Null between sections. */
extern s_lightmap_tag_view *g_level_baked_lighting;  /* Null without a lightmap. */
extern s_machine_portal_mask *g_machine_portal_open_bits;
extern s_breakable_surface_slot_tables g_breakable_surface_slot_tables;

extern s_record_pool *g_level_campaign_handles;
extern s_record_pool *g_level_multiplayer_handles;
extern char const g_map_introduction_path_literal[];
extern char const g_map_campaign_shared_path_literal[];
extern char const g_map_shared_path_literal[];

/* Each local user controls at most one player. */
extern s_record_pool *g_player_records;
extern s_local_player_assignments *g_local_player_assignments;
extern s_player_control_globals_view *g_player_control_globals;

/* The game type runs the match. Capture the Flag and Assault share an engine.
   Unused entries in the table are null. */
extern c_game_engine_interface *g_game_engine_table[k_match_engine_table_size];
extern s_multiplayer_match_state *g_multiplayer_match_state;
extern s_local_engine_state g_game_engine_local_state;

/* Object headers point to the live objects. Each object kind has its own callbacks. */
extern s_record_pool *g_object_headers;
extern s_object_type_definition *g_object_type_definition_table[k_object_type_count];
extern s_device_group_globals g_device_groups;
extern s_record_pool *g_object_widgets;  /* Antennas, cloth and liquids attached to objects. */
extern s_record_pool *g_cloths;
extern s_record_pool *g_decals;
extern s_decal_vertex_cache_view *g_decal_vertex_cache;

/* Sampling advances each index as it consumes channels, even for skipped nodes. */
extern long g_animation_rotation_channel_index;
extern long g_animation_translation_channel_index;
extern long g_animation_scale_channel_index;
extern s_animation_output *g_animation_decode_output;

/* Game state pools survive a save. Other pools can use virtual memory or storage supplied by the caller. */
extern c_data_allocator *g_game_state_allocator;
extern c_data_allocator *g_memory_virtual_allocator;
extern c_data_allocator *g_memory_noop_allocator;  /* The pool already has storage. */

/* Physics can borrow the AI scratch buffers while the AI is idle. */
extern c_physlib_block_release_view *g_physlib_memory_allocator;
extern c_physlib_fixed_memory *g_physlib_scratch_pool;  /* Null while the AI has the buffers. */

/* Physics components link objects to their rigid bodies. Without a BSP or during saves and loads
   that detach bodies, the game checks the saved count against the 512-object limit for bipeds,
   vehicles, machines, crates and creatures. */
extern s_record_pool *g_physlib_components;
extern long *g_physlib_object_count;
extern bool g_physlib_components_enabled;

/* A prop is a record that an AI group shares for each known object or swarm.
   An actor needs its own reference to use the prop. If the actor tracks it, a separate record
   holds the remembered position, search direction and time left. */
extern s_ai_globals *g_ai_shared_state;
extern AI_PLAYER_RECORDS g_ai_player_records;
extern s_record_pool *g_actors;
extern s_record_pool *g_squads;
extern s_record_pool *g_clumps;  /* Actors that share what they know. */
extern s_record_pool *g_joint_states;
extern s_record_pool *g_command_scripts;
extern s_record_pool *g_props;
extern s_record_pool *g_prop_references;
extern s_record_pool *g_prop_trackings;
extern s_record_pool *g_vocalization_records;

extern s_reference g_firing_position_none;
extern s_firing_position_owner_table *g_firing_position_owners;
extern s_record_pool *g_ai_dynamic_firing_points;

/* An actor can end a behavior, keep running it or end its group as well. */
extern short g_actor_behavior_result_none;      /* -1, finished or no selection. */
extern short g_actor_behavior_result_continue;  /* -2 */
extern short g_actor_behavior_result_abort;     /* -3 */

/* A candidate must allow every current state and have its type enabled. The decision stamp
   excludes behaviors for this decision. The running stamp marks those on the actor's stack. */
extern long g_actor_behavior_decision_stamp;
extern long g_actor_behavior_running_stamp;
extern dword g_actor_behavior_state_mask;
extern dword g_actor_behavior_allowed_types[k_actor_behavior_mask_words];

/* The observer keeps a view per local user. The saved array holds the BSP index first,
   then each user's cluster index or NONE. */
extern s_range g_render_clip_distances;
extern s_camera_observer_state_view g_camera_observer_cameras[k_local_player_limit];
extern long *g_camera_observer_saved_clusters;
extern byte *g_camera_scripting_enabled;

extern s_camera_effects_globals *g_camera_effects_globals;
extern s_rumble_globals *g_rumble_state;
extern point3f g_screen_fade_color;
extern byte g_screen_fade_uses_scenario_color;  /* The scenario chooses white or black instead. */

extern s_hud_globals_definition *g_hud_tag_settings;
extern s_draw_string_globals g_text_draw_state;
extern s_bink_globals g_movie_player_state;
extern s_sound_globals *g_sound_globals_definition;
extern s_record_pool *g_object_looping_sounds;
extern s_looping_sound_globals *g_object_looping_sound_globals;

/* NONE until the game first asks for the language. */
extern long g_game_language;

/* In the code g_player_slots means the four slots and not the whole record. A file that defines the record
   has to #undef the name first. */
extern s_player_slots_storage g_player_slots;
#define g_player_slots (g_player_slots.slots)

/* The preferences and mapped input for each controller (player_input_lifecycle.h).
   Connection status seeds has_mapped_state. The input mapper then updates it as samples arrive. */
extern byte g_input_gamepad_globals[sizeof(s_player_gamepad_storage)];

/* The simulation tracks the shared world and its session. Failure to queue a tick or apply
   a player change requests a halt at the next running update. Watcher failure halts immediately. */
extern byte g_simulation_initialized;
extern s_simulation_world *g_simulation_shared_game;
extern s_simulation_world_owner *g_simulation_session_tracker;
extern byte g_simulation_halt_requested;
extern byte g_simulation_halted;

extern s_transport_globals g_transport_globals;
extern s_network_heap_globals g_network_heap;
extern s_record_pool *g_online_tasks;
extern s_session_lobby_globals g_session_lobby_state;
extern s_voice_routing g_voice_routing;

/* An all-zero player identifier means no player. */
extern byte g_network_empty_identifier[k_session_player_id_size];

/* Network time uses the system clock unless pinned to a fixed millisecond count. */
extern byte g_network_time_is_fixed;
extern long g_network_time_fixed_value;

/* The world axes point forward along x, left along y and up along z. */
extern point3f *g_real_math_origin3d;
extern vector3f *g_real_math_zero_vector3d;
extern vector3f *g_real_math_forward3d;
extern vector3f *g_real_math_left3d;
extern vector3f *g_real_math_up3d;

/* Colors in red, green, blue order. The four-component color starts with alpha. */
extern point3f *g_color_rgb_white;
extern point3f *g_color_rgb_black;
extern color4f const *g_color_argb_white;

extern real g_math_real_zero;
extern real const g_math_degrees_to_radians;
extern real g_vector_half_turn_radians;
extern real const g_real_math_two_pi;

/* Shared scales, distances in world units and angles in radians. */
extern real const g_visibility_byte_fraction_scale;
extern real const g_placement_default_leaf_radius;
extern real const g_placement_default_search_radius;
extern real const g_particle_immediate_impact_fraction;
extern real const g_player_look_pitch_threshold;
extern real const g_unit_animation_weight_scale;
extern real const g_physlib_mass_ratio_floor;
extern real const g_view_fallback_horizontal_fov;
extern real const g_character_flight_rest_threshold;

/* Returns the next assigned local user after index. NONE starts at the first user or signals the end.
   This copy of next_user_with_a_player stays inline where the original inlines it. */
static inline long local_player_next_inline(long index)
{
	long result = NONE;

	if (index == NONE)
	{
		index = 0;
	}
	else
	{
		index++;
	}

	for (long i = index; i < (long)k_local_player_limit; i++)
	{
		if (g_local_player_assignments->players_by_user[i] != NONE)
		{
			result = i;
			break;
		}
	}
	return result;
}

enum { k_global_material_size = 0xb4 };  /* an s_global_material (material_impact_response.h) */

/* Returns the bytes of a material in the loaded globals tag, or null for NONE or any index outside the block. */
inline byte *global_material_get(short index)
{
	byte *result = 0;

	if (index != NONE && index >= 0 && index < g_globals_tag->material_count)
		result = g_globals_tag->materials + index * (long)k_global_material_size;
	return result;
}

#endif
