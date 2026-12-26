/* The global state that many source files share: the clock and the options of the game, the tags of the
   loaded map, the pools of players, objects and actors, and the state of the network, the menus, sound and
   input. Most of it is defined in src/globals.cpp. The structs show only what their readers use, and other
   files often view the same memory through types of their own. */
#include "saved_game_variant_types.h"
#include "object_kinds.h"
#include "transport_and_player_cache.h"

#ifndef GLOBALS_H
#define GLOBALS_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "network_configuration_records.h"
#include "input_gamepads.h"
#include "data_array.h"
#include "sound_permutation_choice.h"
#include "layout_checks.h"
#include "tag_links.h"
#include <string.h>

/* The clock of the game. seconds_per_tick gives the tick duration, and scale the speed of the game, where 1 is
   normal. leftover_ticks is the part of a tick that is carried to the next frame. The speed fields hold a
   change of speed over time: the seconds since it began, the seconds it takes, and its first and last
   speed. */
struct s_game_time_globals
{
	bool active;
	byte is_paused;
	short ticks_per_second;
	real seconds_per_tick;
	long game_time;
	real scale;
	real leftover_ticks;
	real speed_timer;
	real speed_duration;
	real speed_initial;
	real speed_final;
};

extern s_game_time_globals *g_game_time_globals;

/* Object headers are 12 bytes each, with the object pointer at offset 8.
   Several files define their own views of s_object_header. */
extern s_record_pool *g_object_headers;

/* the word of flags at offset 0x10a of an object */
struct s_object_flags_10a
{
	byte unknown000[0x10a];
	word bit0 : 1;
	word bit1 : 1;
	word body_depleted : 1;
	word : 13;
};

/* A player in the options of a game. game_results_start copies the identity and the configuration into the
   player's record in the game results. */
struct s_game_options_player
{
	bool active;
	byte unknown01[7];
	byte address[6];
	byte identity[12];
	byte unknown1a[2];
	byte configuration[0x90];
	byte unknownac[0xe4 - 0xac];
};

enum { k_game_cluster_mask_words = 16 };

/* The build of this game. Sessions, map caches and saved results of another build are not used. */
enum { k_game_build_number = 0x2651 };

/* The kind of game that runs (g_current_game->game_type). The main menu is a game too. */
enum e_game_loop_state
{
	_game_state_campaign = 1,
	_game_state_multiplayer = 2,
	_game_loop_state_main_menu = 3
};

/* The game in progress: its options, which game_options_apply fills in from offset 8 on, and what goes on
   in it. simulation_mode is 2 to 5 in a game that runs over the network,
   and 4 on a client that leaves the outcome of events to the host. id_a
   and id_b together are the random id of the game, campaign_id and map_id identify the level.
   difficulty goes from 0 to 3. focus_type tells whether the game focuses on nothing (0), an object (1) or a
   cluster. */
struct s_current_game
{
	byte is_initializing_map;
	byte map_active;
	short active_bsp_index;
	byte unknown04[4];
	long game_type;
	char simulation_mode;
	byte network_session_kind;
	short ticks_per_second;
	long id_a;
	long id_b;
	byte unknown18[4];
	long campaign_id;
	long map_id;
	char map_path[0x100];
	byte unknown124[0x130 - 0x124];
	bool flag130;
	byte unknown131;
	short difficulty;
	union { bool is_cooperative; byte is_cooperative_byte; };
	byte unknown135[0x138 - 0x135];
	long variant_index;
	byte variant_header[0x180 - 0x13c];
	long engine_index;
	union
	{
		dword rule_flags;
		struct
		{
			dword bit0 : 1;
			dword bit1 : 1;
			dword grants_combat_trait : 1;
			dword unknown : 9;
			dword has_damage_bonus : 1;
			dword has_damage_resistance : 1;
		} variant_flags;
	};
	long round_limit;
	long score_to_win;
	union { long round_time_limit; short round_time_limit_low; };
	byte unknown194[0x1b4 - 0x194];
	long living_player_limit;
	long lives_per_round;
	long respawn_time;
	long suicide_penalty_time;
	byte unknown1c4[0x1e0 - 0x1c4];
	long team_scoring;
	long team_respawn_mode;
	long betrayal_penalty_time;
	byte unknown1ec[0x208 - 0x1ec];
	signed char vehicle_respawn_rate;
	byte unknown209[0x210 - 0x209];
	union { char map_pickup_palette; signed char signed_map_pickup_palette; };
	signed char weapon_respawn_rate;
	union { char primary_starting_weapon; byte primary_starting_weapon_byte; };
	char secondary_starting_weapon;
	byte unknown214[0x22c - 0x214];
	union
	{
		byte engine_flags;
		struct
		{
			dword bit0 : 1;
			dword bit1 : 1;
			dword grants_combat_trait : 1;
			dword bit3 : 1;
			dword bit4 : 1;
			dword bit5 : 1;
			dword juggernaut_resists_damage : 1;
			dword unknown : 25;
		} flags22c_bits;
		struct
		{
			dword : 2;
			dword extra_damage : 1;
			dword damage_resistance : 1;
			dword camouflage : 1;
			dword : 27;
		} hill_traits;
		struct
		{
			word territory_count;
			short territory_neutralization_time;
		};
	};
	union
	{
		long divisor;
		struct { short mode_setting, ball_carrier_damage; };
	};
	short ball_carrier_speed;
	short ball_marker_mode;
	byte unknown238[4];
	long objective_marker_mode;
	long team_mode;
	union { short scale_a; short bomb_arming_time; };
	short scale_b;
	byte unknown248[0x2dc - 0x248];
	s_game_options_player players[16];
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
	/* game_clusters_update keeps one bit per cluster for visibility to any player and to local players.
	   Both masks use the camera in the main menu and can include the scripted camera's view.
	   Active clusters include the first mask, clusters with actors and those visible from the focus. */
	dword visible_clusters[k_game_cluster_mask_words];
	dword locally_visible_clusters[k_game_cluster_mask_words];
	dword active_clusters[k_game_cluster_mask_words];
	bool includes_camera_visibility;
	byte unknown11f9;
	short focus_type;
	union
	{
		long focus_object_index;
		short focus_cluster_index;
	};
};
CHECK_SIZE(s_current_game, 0x1200);
CHECK_OFFSET(s_current_game, game_type, 8);
CHECK_OFFSET(s_current_game, is_cooperative_byte, 0x134);
CHECK_OFFSET(s_current_game, engine_index, 0x180);
CHECK_OFFSET(s_current_game, rule_flags, 0x184);
CHECK_OFFSET(s_current_game, round_limit, 0x188);
CHECK_OFFSET(s_current_game, score_to_win, 0x18c);
CHECK_OFFSET(s_current_game, round_time_limit_low, 0x190);
CHECK_OFFSET(s_current_game, respawn_time, 0x1bc);
CHECK_OFFSET(s_current_game, suicide_penalty_time, 0x1c0);
CHECK_OFFSET(s_current_game, team_scoring, 0x1e0);
CHECK_OFFSET(s_current_game, team_respawn_mode, 0x1e4);
CHECK_OFFSET(s_current_game, betrayal_penalty_time, 0x1e8);
CHECK_OFFSET(s_current_game, vehicle_respawn_rate, 0x208);
CHECK_OFFSET(s_current_game, map_pickup_palette, 0x210);
CHECK_OFFSET(s_current_game, weapon_respawn_rate, 0x211);
CHECK_OFFSET(s_current_game, primary_starting_weapon, 0x212);
CHECK_OFFSET(s_current_game, secondary_starting_weapon, 0x213);
CHECK_OFFSET(s_current_game, objective_marker_mode, 0x23c);
CHECK_OFFSET(s_current_game, team_mode, 0x240);
CHECK_OFFSET(s_current_game, bomb_arming_time, 0x244);
CHECK_OFFSET(s_current_game, active_ragdoll_count, 0x1130);
CHECK_OFFSET(s_current_game, revert_ticks_left, 0x1124);
CHECK_OFFSET(s_current_game, visible_clusters, 0x1138);
CHECK_OFFSET(s_current_game, locally_visible_clusters, 0x1178);
CHECK_OFFSET(s_current_game, active_clusters, 0x11b8);
CHECK_OFFSET(s_current_game, includes_camera_visibility, 0x11f8);

extern s_current_game *g_current_game;

/* the color of a timed message, and for how many ticks it is shown and then fades */
struct s_hud_timed_message_definition
{
	dword color;
	byte unknown04[0x1c - 0x4];
	short display_ticks;
	short fade_ticks;
};

struct s_hud_warning_icon_definition
{
	byte unknown00[0x4];
	long bitmap_index;
	byte unknown08[0x4];
	long shader_index;
	short sequence_index;
	byte unknown12[0x6];
	long sound_index;
};
CHECK_SIZE(s_hud_warning_icon_definition, 0x1c);
CHECK_OFFSET(s_hud_warning_icon_definition, bitmap_index, 0x4);
CHECK_OFFSET(s_hud_warning_icon_definition, shader_index, 0xc);
CHECK_OFFSET(s_hud_warning_icon_definition, sequence_index, 0x10);
CHECK_OFFSET(s_hud_warning_icon_definition, sound_index, 0x18);

struct s_hud_marker_label_definition;
struct s_hud_marker_icon_definition;
struct s_interface_sound_entry;

struct s_interface_sound_block
{
	long count;
	s_interface_sound_entry const *entries;
};
CHECK_SIZE(s_interface_sound_block, 0x8);
CHECK_OFFSET(s_interface_sound_block, count, 0x0);
CHECK_OFFSET(s_interface_sound_block, entries, 0x4);

// The two HUD styles each use four textures for the panel behind a hint.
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

/* The HUD globals tag of the current map: the timing and the colors of messages, the range of the motion
   sensor, and the tag with the strings of the HUD. */
struct s_hud_globals_definition
{
	byte unknown00[0x58];
	real display_time;
	real fade_time;
	byte unknown60[0x80 - 0x60];
	real line_spacing;
	byte unknown84[0xa4 - 0x84];
	dword message_color;
	dword alternate_tutorial_color;
	byte unknownac[0xb6 - 0xac];
	byte tutorial_color_flags;
	byte unknownb7[0xcc - 0xb7];
	s_hud_timed_message_definition timed_message;
	byte unknownec[0x120 - 0xec];
	long unknown120;                    /* the index of a tag. Without it no waypoint of a script shows. */
	byte unknown124[0x290 - 0x124];
	real motion_sensor_range;
	real motion_sensor_minimum_speed;
	byte unknown298[0x29c - 0x298];
	short default_title_bounds[4]; /* a short_rectangle2d, for the titles of a cutscene that have no bounds */
	byte unknown2a4[0x3fc - 0x2a4];
	long string_list;
	long warning_icon_count;
	s_hud_warning_icon_definition *warning_icons;
	long label_count;
	s_hud_marker_label_definition *labels;
	long image_count;
	s_hud_marker_icon_definition *images;
	s_interface_sound_block sounds;
	byte unknown420[0xc];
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
CHECK_OFFSET(s_hud_globals_definition, unknown120, 0x120);
CHECK_OFFSET(s_hud_globals_definition, default_title_bounds, 0x29c);
CHECK_OFFSET(s_hud_globals_definition, string_list, 0x3fc);
CHECK_OFFSET(s_hud_globals_definition, warning_icon_count, 0x400);
CHECK_OFFSET(s_hud_globals_definition, warning_icons, 0x404);
CHECK_OFFSET(s_hud_globals_definition, label_count, 0x408);
CHECK_OFFSET(s_hud_globals_definition, labels, 0x40c);
CHECK_OFFSET(s_hud_globals_definition, image_count, 0x410);
CHECK_OFFSET(s_hud_globals_definition, images, 0x414);
CHECK_OFFSET(s_hud_globals_definition, sounds, 0x418);
CHECK_OFFSET(s_hud_globals_definition, prompt_sound, 0x42c);
CHECK_OFFSET(s_hud_globals_definition, alternate_prompt_sound, 0x434);
CHECK_OFFSET(s_hud_globals_definition, boot_betrayer_prompt, 0x438);
CHECK_OFFSET(s_hud_globals_definition, betrayal_message, 0x43c);
CHECK_OFFSET(s_hud_globals_definition, hint_shader_index, 0x444);
CHECK_OFFSET(s_hud_globals_definition, hint_panel, 0x448);
CHECK_OFFSET(s_hud_globals_definition, alternate_hint_panel, 0x468);

extern s_hud_globals_definition *g_hud_tag_settings;

/* the team that each of the nine bases of a map was given to, or -1 (ctf_goal_get_team) */
struct s_name18
{
	word c[9];
};

/* A death marker lasts until the player respawns. */
struct s_game_engine_player_state
{
	byte has_death_marker;
	byte unknown01[3];
	point3f death_position;
	word death_marker_duration_ticks;
	word death_marker_remaining_ticks;
	byte waypoint_action;
	byte unknown15[3];
};

/* the state of the game engine that runs; each engine keeps its own layout in it */
struct s_stats
{
	long l[9];
};

/* a multiplayer teleporter (teleporters.cpp): the entrance marker (type 7) and the exit marker (type 8)
   that share a key */
struct s_teleporter
{
	long entrance_marker_index;
	long exit_marker_index;
	long recharge_ticks;        /* ticks until the teleporter works again */
	long blocked_message_ticks; /* ticks until the blocked message shows again */
};
CHECK_SIZE(s_teleporter, 0x10);

enum
{
	k_variant_player_limit = 0x10,
	k_variant_team_limit = 8
};

// The lists are in display order. Each rank is twice the number ahead plus one for a tie.
struct s_score_display
{
	long players[k_variant_player_limit];
	short teams[k_variant_team_limit];
	char player_ranks[k_variant_player_limit];
	char team_ranks[k_variant_team_limit];
	short player_count;
	short team_count;
};
CHECK_SIZE(s_score_display, 0x6c);

/* The score lookup steps from the table header in row-sized strides, then reads four bytes ahead. */
struct s_player_score_view
{
	byte unknown00[4];
	short round_score;
	byte unknown06[0x1c - 0x6];
};

struct s_team_score_view
{
	byte unknown00[4];
	short round_score;
	byte unknown06[0x12 - 0x6];
};

/* the scores of the 16 players and the 8 teams */
struct s_statborg_score_view
{
	s_player_score_view players[k_variant_player_limit];
	s_team_score_view teams[k_variant_team_limit];
	byte unknown250[0x254 - 0x250];
};
CHECK_SIZE(s_player_score_view, 0x1c);
CHECK_SIZE(s_team_score_view, 0x12);
CHECK_SIZE(s_statborg_score_view, 0x254);

/* The statistics of the match: nine shorts of a team, and the same nine at the start of a player's record.
   Each row starts with the round score. */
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
	short kill_streak;
	short kill_chain;
	byte unknown16[2];
	long last_kill_time;
};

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

/* The kill counter steps from the header in strides of 0x1c. Its player starts four bytes later. */
struct s_statborg_player_lookup
{
	byte unknown00[4];
	s_statborg_player player;
};
CHECK_SIZE(s_statborg_player_lookup, 0x20);
CHECK_OFFSET(s_statborg_player_lookup, player, 4);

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
CHECK_OFFSET(s_statborg_player, kill_streak, 0x12);
CHECK_OFFSET(s_statborg_player, kill_chain, 0x14);
CHECK_OFFSET(s_statborg_player, last_kill_time, 0x18);
CHECK_OFFSET(s_statborg_team, total_score, 2);
CHECK_SIZE(s_statborg_team, 0x12);
CHECK_SIZE(s_statborg, 0x254);
CHECK_OFFSET(s_statborg, players, 4);
CHECK_OFFSET(s_statborg, teams, 0x1c4);

/* a multiplayer item that the scenario places on the map */
struct s_netgame_entry_state
{
	long index;
	short respawn_time;
	short abandoned_time;
};

/* an objective item of the match, such as a flag, a bomb or a ball */
struct s_game_engine_object_entry
{
	long object_index;
	short objective_slot;
	byte unknown06[2];
	long carrier_unit_index;
	long carrier_player_index;
};

/* The replicated view reads the round clock as an unsigned word and looks up scores from the header. */
struct s_multiplayer_match_state
{
	byte unknown00[6];
	word teams_in_play;
	word assigned_teams;
	word selectable_teams;
	word playing_teams;
	word participating_teams;
	s_name18 name;
	byte unknown22[2];
	dword globals_entity_index;
	long statborg_entity_index;              /* the entity that sends scores to the other machines */
	long slots[16];
	short round_state;
	word current_round_index;
	long round_start_time;
	byte unknown74[0xe0 - 0x74];
	word round_time;
	byte unknowne2[2];
	real local_fades[4];
	byte fade_flags;
	byte unknownf5[0xfa - 0xf5];
	short inactive_ticks;
	s_stats stats;
	byte unknown120[0x304 - 0x120];
	s_statborg_score_view score_view;
	s_game_engine_player_state players[16];
	long update_time;
	long connection_statistics[4];
	byte unknown6ec[0xafc - 0x6ec];
	s_teleporter teleporters[16];
	long teleporter_count;
	long round_transition_ticks;
	long requested_round_state;
	bool has_finished;
	byte unknownc09[3];
	long item_lifetime_mode;
	union
	{
		word match_size_flags;
		byte match_size_flags_low;
		struct
		{
			byte is_large_match : 1;
			byte : 7;
		};
	};
	byte unknownc12[2];
	long engine_index;
	byte unknownc18[0x84];
};
CHECK_SIZE(s_multiplayer_match_state, 0xc9c);
CHECK_OFFSET(s_multiplayer_match_state, round_start_time, 0x70);
CHECK_OFFSET(s_multiplayer_match_state, local_fades, 0xe4);
CHECK_OFFSET(s_multiplayer_match_state, fade_flags, 0xf4);
CHECK_OFFSET(s_multiplayer_match_state, inactive_ticks, 0xfa);
CHECK_OFFSET(s_multiplayer_match_state, round_transition_ticks, 0xc00);
CHECK_OFFSET(s_multiplayer_match_state, item_lifetime_mode, 0xc0c);
CHECK_OFFSET(s_multiplayer_match_state, match_size_flags, 0xc10);
CHECK_OFFSET(s_multiplayer_match_state, score_view, 0x304);
CHECK_OFFSET(s_multiplayer_match_state, players, 0x558);
CHECK_OFFSET(s_multiplayer_match_state, teleporters, 0xafc);
CHECK_OFFSET(s_multiplayer_match_state, engine_index, 0xc14);

extern s_multiplayer_match_state *g_multiplayer_match_state;

/* the engine object of each multiplayer game type by engine index (game_engine_interface.h), or null */
class c_game_engine_interface;
extern c_game_engine_interface *g_game_engine_table[k_match_engine_table_size];

/* the most players on one machine, each with a view and a camera of its own */
enum { k_local_player_limit = 4 };

/* The player that each of the four local users has, or NONE. It is the start of s_players_globals
   (player_lifecycle.h). */
struct s_index_table
{
	byte unknown00[6];
	byte control_disabled;  /* by a script or a cutscene; characters can control the players' units then */
	byte allows_look_only;
	short user_count;
	byte unknown0a[2];
	long entries[k_local_player_limit];
};

CHECK_OFFSET(s_index_table, control_disabled, 6);
CHECK_OFFSET(s_index_table, user_count, 8);
extern s_index_table *g_local_player_assignments;

/* Gets the next local user that has a player, starting with the first for NONE, or NONE after the last. It
   is the inline copy of players_next_active_local_player, for the places where the original's code has it
   inline. */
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

	for (long i = index; i < 4; i++)
	{
		if (g_local_player_assignments->entries[i] != NONE)
		{
			result = i;
			break;
		}
	}
	return result;
}

/* The checkpoint that scripts asked for and that waits for a safe moment. stage is 0 when there is none;
   checkpoint_sequence_update tells what the other stages do. safe_check_count counts the checks in a row
   that found the moment safe. blocking_object_index is the object that held back the last check, or
   NONE. */
struct s_sequence_globals
{
	long stage;
	long retry_delay_ticks;
	long start_time;
	short safe_check_count;
	long blocking_object_index;
};

extern s_sequence_globals g_checkpoint_sequence_globals;

struct s_simulation_world;
struct s_simulation_world_owner;
extern byte g_simulation_initialized;
extern s_simulation_world *g_simulation_shared_game;
extern s_simulation_world_owner *g_simulation_session_tracker;
extern byte *g_camera_scripting_enabled;
extern long *g_camera_observer_saved_clusters;
extern s_record_pool *g_object_looping_sounds;
extern s_record_pool *g_decals;
extern s_record_pool *g_level_multiplayer_handles;
extern s_record_pool *g_level_campaign_handles;

enum
{
	k_impulse_sound_slot_count = 16
};

/* An impulse sound on the object source_index. The slot remembers the sound tag, its permutation
   and the tick when playback began so sound_impulse_update_unit_animations can move the object. */
struct s_impulse_sound_slot
{
	long tag_index;
	long start_time;
	long source_index;
	s_sound_permutation_choice permutation;
	bool active;
	byte unknown0f;
};

/* The state of the looping sounds, a part of the saved game. indices has two entries for each of the four
   listeners: the looping sound of the background and the tag of the sound environment. scales has a number
   from 0 to 65535 for each portal of a machine, which sound_portal_get_obstruction reads. */
struct s_looping_sound_globals
{
	long indices[8];
	long latest_sound_end_time;
	long ducking_end_time;
	word scales[0x80];
	s_impulse_sound_slot slots[k_impulse_sound_slot_count];
	real gains[4];
	long filter_frequency;
	real filter_gain;
	bool allows_cutscene_loops;
	bool skip_environment_refresh;
	byte unknown242[2];
};

extern s_looping_sound_globals *g_object_looping_sound_globals;

/* The movie that is played (movie_player.cpp). The permanent memory is one block that the movie decoder and
   the texture of the frames share. */
struct s_bink_globals
{
	byte initialized;
	byte has_vblank_override;
	byte needs_frame_decode;
	byte can_skip;
	byte finished;
	byte unknown05[3];
	dword flags;
	/* Points to the open movie, or is null when none is playing */
	void *movie;
	short width;
	short height;
	dword copy_flags;
	struct D3DTexture *texture;
	byte texture_header[0x14];	/* the header of the texture, which bink_create_frame_texture fills in */
	byte unknown30[0x3c - 0x30];
	byte material[0xd4 - 0x3c];
	byte *permanent_memory;
	long permanent_memory_used;
	long permanent_memory_size;
};

extern s_bink_globals g_movie_player_state;

/* The cache of the decal vertices, an s_page_cache_allocator (physical_memory.h), and the hash table that finds
   the actor that owns a firing position. Only the allocator of each is shown and the callbacks, which are
   set again after a saved game is loaded. */
struct s_decal_vertex_cache_view
{
	byte unknown00[0x20];
	void (__stdcall *on_block_evict)(long);
	long (__stdcall *busy_proc)(long);
	byte unknown28[0x6c - 0x28];
	c_data_allocator *allocator;
};

struct s_firing_position_owner_table
{
	byte unknown00[0x2c];
	long (__stdcall *hash_proc)(long key);
	bool (__stdcall *compare_proc)(long a, long b);
	c_data_allocator *allocator;
};

extern s_decal_vertex_cache_view *g_decal_vertex_cache;
extern s_firing_position_owner_table *g_firing_position_owners;

/* The tags of the loaded map, by tag index. The pointer to the data of a tag is read through the type that
   belongs to the tag. */
struct s_bitmap_tag;
struct s_sound_history_class_table;
struct s_sound_tag_data;
struct s_tag_flags;
struct s_tag_instance
{
	byte group_and_index[8];
	union
	{
		s_tag_flags *flags;
		s_sound_history_class_table *data;
		s_bitmap_tag *group;
		s_sound_tag_data *sound;
		byte *bytes;
	};
	byte unknown0c[4];
};

extern s_tag_instance *g_tag_instances;

/* the point (0, 0, 0) */
extern point3f *g_real_math_origin3d;

struct s_tag_header
{
	byte unknown00[4];
	dword datum_index;
};

struct s_damage_table;
struct s_view_path_tag;
struct s_player_control_settings;
struct s_unit_player_settings;
struct s_campaign_path_table;
struct s_campaign_level_table;
struct s_ai_globals_definition;
struct s_unit_action_grenade;

/* The map's globals tag holds settings shared by all scenarios. index identifies the multiplayer globals.
   Readers check header before using header_alt for sound settings and check each catalog block before use. */
struct s_tag_header_globals
{
	byte unknown00[0xc0 - 0x0];
	union { s_tag_header *header; long sound_globals_count; };
	union { s_tag_header *header_alt; byte *sound_globals; };
	long ai_globals_count;
	s_ai_globals_definition *ai_globals;
	byte unknownd0[4];
	s_damage_table *damage_table;
	byte unknownd8[0xec - 0xd8];
	s_view_path_tag *camera_tracks;
	byte unknownf0[0xf4 - 0xf0];
	union { byte *player_control; s_player_control_settings *player_control_settings; };
	void *difficulty_table_present;
	real *difficulty_modifiers;
	union { void *grenade_types_present; long grenade_type_count; };
	union { byte *grenade_types; s_unit_action_grenade *action_grenades; };
	long render_globals_count;
	byte *render_globals;
	byte unknown110[0x134 - 0x110];
	union { byte *player_information; s_unit_player_settings *zoom_settings; s_unit_player_settings *grenade_throw_settings; };
	byte unknown138[0x144 - 0x138];
	byte *falling_damage;
	byte unknown148[0x150 - 0x148];
	long material_count;
	byte *materials;
	byte unknown158[0x16c - 0x158];
	long index;
	void *has_campaign_paths;
	s_campaign_path_table *campaign_paths;
	void *has_level_definitions;
	s_campaign_level_table *level_definitions;
	byte unknown180[0x184 - 0x180];
	long lighting_parameters_index;
};
CHECK_OFFSET(s_tag_header_globals, sound_globals_count, 0xc0);
CHECK_OFFSET(s_tag_header_globals, sound_globals, 0xc4);
CHECK_OFFSET(s_tag_header_globals, ai_globals_count, 0xc8);
CHECK_OFFSET(s_tag_header_globals, ai_globals, 0xcc);
CHECK_OFFSET(s_tag_header_globals, grenade_type_count, 0x100);
CHECK_OFFSET(s_tag_header_globals, action_grenades, 0x104);
CHECK_SIZE(s_tag_header_globals, 0x188);
CHECK_OFFSET(s_tag_header_globals, header, 0xc0);
CHECK_OFFSET(s_tag_header_globals, header_alt, 0xc4);
CHECK_OFFSET(s_tag_header_globals, damage_table, 0xd4);
CHECK_OFFSET(s_tag_header_globals, camera_tracks, 0xec);
CHECK_OFFSET(s_tag_header_globals, player_control, 0xf4);
CHECK_OFFSET(s_tag_header_globals, player_control_settings, 0xf4);
CHECK_OFFSET(s_tag_header_globals, difficulty_table_present, 0xf8);
CHECK_OFFSET(s_tag_header_globals, difficulty_modifiers, 0xfc);
CHECK_OFFSET(s_tag_header_globals, grenade_types_present, 0x100);
CHECK_OFFSET(s_tag_header_globals, grenade_types, 0x104);
CHECK_OFFSET(s_tag_header_globals, render_globals_count, 0x108);
CHECK_OFFSET(s_tag_header_globals, render_globals, 0x10c);
CHECK_OFFSET(s_tag_header_globals, player_information, 0x134);
CHECK_OFFSET(s_tag_header_globals, zoom_settings, 0x134);
CHECK_OFFSET(s_tag_header_globals, grenade_throw_settings, 0x134);
CHECK_OFFSET(s_tag_header_globals, falling_damage, 0x144);
CHECK_OFFSET(s_tag_header_globals, material_count, 0x150);
CHECK_OFFSET(s_tag_header_globals, materials, 0x154);
CHECK_OFFSET(s_tag_header_globals, index, 0x16c);
CHECK_OFFSET(s_tag_header_globals, has_campaign_paths, 0x170);
CHECK_OFFSET(s_tag_header_globals, campaign_paths, 0x174);
CHECK_OFFSET(s_tag_header_globals, has_level_definitions, 0x178);
CHECK_OFFSET(s_tag_header_globals, level_definitions, 0x17c);
CHECK_OFFSET(s_tag_header_globals, lighting_parameters_index, 0x184);


extern s_tag_header_globals *g_globals_tag;

/* gets a material of the globals tag, or null; each has 0xb4 bytes, and their count is at offset 0x150 */
inline byte *global_material_get(short index)
{
	byte *result = 0;

	if (index != NONE && index >= 0 && index < g_globals_tag->material_count)
		result = g_globals_tag->materials + index * 0xb4;
	return result;
}

/* the vector (0, 0, 0) */
extern vector3f *g_real_math_zero_vector3d;

/* What the animation samplers share with the decoders of the codecs' channels
   (animation_channel_decoders.h). The three indices count the rotation, translation and scale channels
   decoded so far, which gives the next one to read. The decoders write the node to
   *g_animation_decode_output. */
struct s_animation_data;
struct s_animation_output;
extern long g_animation_rotation_channel_index;
extern long g_animation_translation_channel_index;
extern long g_animation_scale_channel_index;
extern s_animation_output *g_animation_decode_output;

/* the definition of each object type, by type */
struct s_object_type_definition;
extern s_object_type_definition *g_object_type_definition_table[k_object_type_count];


/* the unit vectors along the axes: forward is x, left is y and up is z */
extern vector3f *g_real_math_forward3d;
extern vector3f *g_real_math_left3d;
extern vector3f *g_real_math_up3d;
/* allocates nothing; for pools that are built in memory that exists already */
extern c_data_allocator *g_memory_noop_allocator;
/* pi, half a turn in radians */
extern real g_vector_half_turn_radians;

extern s_record_pool *g_online_tasks;
/* the players, 0x21c bytes each */
extern s_record_pool *g_player_records;

/* The interface of the allocators of the network code. get_info returns whether the block is
   one of the allocator's. When allocate finds no room, network_heap_allocate calls compact and tries
   again. */
class c_allocator
{
public:
	virtual void release(void *block, long size) {}
	virtual bool get_info(void *block, void *info) { return false; }
	virtual void slot2() {}
	virtual void slot3() {}
	virtual void slot4() {}
	virtual void *allocate(long size, long a, long b) { return 0; }
	virtual void slot6() {}
	virtual void slot7() {}
	virtual void slot8() {}
	virtual void slot9() {}
	virtual void compact(long size) {}
	virtual void slot11() {}
	virtual void slot12() {}
	virtual void dispose(long flags) {}
};

/* an allocator and the number of its live blocks */
struct s_allocator_globals
{
	c_allocator *allocator;
	long count;
	byte unknown08;

	~s_allocator_globals()
	{
		if (allocator)
		{
			allocator->dispose(1);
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

extern s_network_heap_globals g_network_heap;

/* what a network slot of a breakable surface stands for: the instance of the structure's geometry (a), NONE
   for the structure itself, and the number of the surface in it (b) */
struct s_slot_pair
{
	long a;
	long b;
};

/* The network slots of the breakable surfaces (breakable_surface_groups.cpp), 256 in eight groups of 32.
   entry_slots gives the slot of each surface of the structure, and owner_entry_slots that of each surface
   of an instance, 0xff for none. slot_identifiers holds the simulation entity of each group, or NONE.
   slot_pairs leads back from a slot to its surface. */
struct s_slot_table_globals
{
	long assigned_entry_count;
	long active_slot_count;
	byte entry_slots[0x100];
	byte owner_entry_slots[0x400][8];
	long slot_identifiers[8];
	s_slot_pair slot_pairs[0x100];
};

extern s_slot_table_globals g_breakable_surface_slot_tables;

/* Havok uses this allocator for shapes, bodies and other physics data. */
/* Physics returns a tagged block through slot five of its allocator. */
class c_havok_block_release_view
{
public:
	virtual void allocate() = 0;
	virtual void release() = 0;
	virtual void allocate_aligned() = 0;
	virtual void release_aligned() = 0;
	virtual void allocate_block() = 0;
	virtual void *release_block(long block, long size, long tag) = 0;
};

extern c_havok_block_release_view *g_havok_memory_allocator;

extern real g_math_real_zero;

extern s_record_pool *g_actors;

/* the clumps: groups of actors that share what they know */
extern s_record_pool *g_clumps;

/* A marker of the scenario, such as the place of a flag or one end of a teleporter. key_a is its type, and
   all three keys are what marker_find_matching looks for. The flags tell in which kinds of flag game it is
   used: bit 0 with an item for each team, 1 with a single defending team, 2 with a neutral item. */
struct s_marker_entry
{
	point3f position;
	byte facing_angle[4];
	short key_a;
	short key_b;
	short key_c;
	word flags;
	byte unknown18[8];
};

struct s_light_placement;
struct s_placed_light_kind;

/* The scenario tag of the loaded map. It lists a trigger volume for each kill volume. structure_references has an
   element for each structure bsp, and g_scenario_loaded_structure is the index of the loaded one. */
struct s_scenario_trigger_volume;
struct s_scenario_netgame_equipment;
struct s_squad_tree_group_definition;
struct s_squad_placement_definition;
struct s_squad_tree_squad_definition;
struct s_firing_zone_area_table;
struct s_candidate_block;
struct s_candidate_positions_block;
struct s_hs_script;
struct s_hs_global;
struct s_cutscene_title_definition;
struct s_structure_bsp_reference;
struct s_scenario_order;
struct s_ai_scene;
struct s_ai_trigger;
struct s_tag_reference;
struct s_weapon_rule;

struct s_fog_entry;
struct s_planar_fog_entry;

/* A place where players start. */
struct s_scenario_starting_location
{
	point3f position;
	real yaw;
	byte unknown10[0x2c - 0x10];
	/* The model that a player of the campaign has, or NONE. That of the first location also tells which of a player's two
	   loadouts carries over between levels. */
	short representation_index;
	byte unknown2e[0x34 - 0x2e];
};
CHECK_SIZE(s_scenario_starting_location, 0x34);
CHECK_OFFSET(s_scenario_starting_location, representation_index, 0x2c);

struct s_loaded_scenario
{
	byte unknown00[8];
	long sky_count;
	s_tag_reference *skies;
	short type;                            /* an e_map_type (map_types.h) */
	byte flags;
	byte unknown13[0x1c - 0x13];
	real north_angle;
	byte unknown20[0x4c - 0x20];
	byte *object_names;
	byte unknown50[0x7c - 0x50];
	byte *vehicle_palette;
	byte unknown80[0x90 - 0x80];
	long weapon_placement_count;
	byte *weapon_placements;
	long weapon_palette_count;
	byte *weapon_palette;
	byte unknowna0[0xe8 - 0xa0];
	long light_placement_count;
	s_light_placement *light_placements;
	long light_palette_count;
	s_placed_light_kind *light_palette;
	long starting_profile_count;
	byte *starting_profiles;
	long starting_location_count;
	s_scenario_starting_location *starting_locations;
	byte unknown108[0x10c - 0x108];
	union
	{
		s_scenario_trigger_volume *trigger_volume_entries;
		byte *trigger_volumes;
	};
	byte unknown110[0x118 - 0x110];
	long marker_count;
	s_marker_entry *marker_entries;
	long equipment_count;
	union { byte *equipment_data; s_scenario_netgame_equipment *equipment; };
	long weapon_rule_count;
	s_weapon_rule *weapon_rules;
	long relocation_count;
	byte *relocations;
	byte unknown138[0x150 - 0x138];
	long style_count;
	byte *styles;
	long group_count;
	union { byte *squad_groups; s_squad_tree_group_definition *groups; };
	long squad_count;
	union { byte *squad_data; s_squad_placement_definition *squads; s_squad_tree_squad_definition *squad_tree; };
	long zone_count;
	union { byte *zones; s_firing_zone_area_table *firing_zones; s_candidate_block *candidate_zones; s_candidate_positions_block *position_zones; };
	long ai_scene_count;
	s_ai_scene *ai_scenes;
	long character_count;
	union { byte *characters; s_tag_reference *character_references; };
	byte unknown180[0x198 - 0x180];
	long script_string_size;
	char *script_strings;
	byte unknown1a0[0x1b8 - 0x1a0];
	long script_count;
	union { s_hs_script *scripts; byte *script_data; };
	long global_count;
	union { byte *global_data; s_hs_global *globals; };
	byte unknown1c8[0x1e4 - 0x1c8];
	byte *cutscene_flags;
	byte unknown1e8[0x1f4 - 0x1e8];
	s_cutscene_title_definition *cutscene_titles;
	byte unknown1f8[0x204 - 0x1f8];
	long title_strings_index;
	byte unknown208[0x20c - 0x208];
	long hud_messages_tag_index;  /* the texts and timed messages of the map, or NONE */
	long structure_count;
	union { s_structure_bsp_reference *structure_references; byte *structures; };
	byte unknown218[0x230 - 0x218];
	long kill_volume_count;
	short *kill_volume_triggers;
	byte unknown238[0x240 - 0x238];
	long order_count;
	union { byte *order_data; s_scenario_order *orders; };
	long ai_trigger_count;
	s_ai_trigger *ai_triggers;
	byte unknown250[0x33c - 0x250];
	long lighting_parameters_index;  /* or NONE, for those of the globals tag */
	long fog_entry_count;
	s_fog_entry *fog_entries;
	long planar_fog_count;
	s_planar_fog_entry *planar_fogs;
	byte unknown350[0x35c - 0x350];
	long subtitle_strings_index;
	byte unknown360[0x378 - 0x360];
	long reference_count;
	union { s_tag_reference const *references; long *reference_words; };
	byte unknown380[0x3a4 - 0x380];
	long territory_string_list_index;
	byte unknown3a8[0x3b0 - 0x3a8];
	long ai_dialogue_globals_count;
	s_tag_reference *dialogue_tag_references;
	byte unknown3b8[0x3bc - 0x3b8];
	long objectives_string_list_index;  /* the texts of the mission's objectives, or NONE */
	long interpolator_count;  /* of the values that change over time (scenario_value_interpolation.h) */
	byte unknown3c4[0x3d0 - 0x3c4];
	long filter_count;
	byte *filters;
};
CHECK_SIZE(s_loaded_scenario, 0x3d8);
CHECK_OFFSET(s_loaded_scenario, ai_scene_count, 0x170);
CHECK_OFFSET(s_loaded_scenario, ai_scenes, 0x174);
CHECK_OFFSET(s_loaded_scenario, ai_trigger_count, 0x248);
CHECK_OFFSET(s_loaded_scenario, ai_triggers, 0x24c);
CHECK_OFFSET(s_loaded_scenario, weapon_rule_count, 0x128);
CHECK_OFFSET(s_loaded_scenario, weapon_rules, 0x12c);
CHECK_OFFSET(s_loaded_scenario, kill_volume_count, 0x230);
CHECK_OFFSET(s_loaded_scenario, kill_volume_triggers, 0x234);
CHECK_OFFSET(s_loaded_scenario, sky_count, 0x8);
CHECK_OFFSET(s_loaded_scenario, type, 0x10);
CHECK_OFFSET(s_loaded_scenario, flags, 0x12);
CHECK_OFFSET(s_loaded_scenario, north_angle, 0x1c);
CHECK_OFFSET(s_loaded_scenario, object_names, 0x4c);
CHECK_OFFSET(s_loaded_scenario, vehicle_palette, 0x7c);
CHECK_OFFSET(s_loaded_scenario, weapon_placement_count, 0x90);
CHECK_OFFSET(s_loaded_scenario, weapon_placements, 0x94);
CHECK_OFFSET(s_loaded_scenario, weapon_palette_count, 0x98);
CHECK_OFFSET(s_loaded_scenario, weapon_palette, 0x9c);
CHECK_OFFSET(s_loaded_scenario, light_placement_count, 0xe8);
CHECK_OFFSET(s_loaded_scenario, starting_profile_count, 0xf8);
CHECK_OFFSET(s_loaded_scenario, starting_profiles, 0xfc);
CHECK_OFFSET(s_loaded_scenario, starting_locations, 0x104);
CHECK_OFFSET(s_loaded_scenario, territory_string_list_index, 0x3a4);
CHECK_OFFSET(s_loaded_scenario, objectives_string_list_index, 0x3bc);
CHECK_OFFSET(s_loaded_scenario, trigger_volume_entries, 0x10c);
CHECK_OFFSET(s_loaded_scenario, trigger_volumes, 0x10c);
CHECK_OFFSET(s_loaded_scenario, marker_count, 0x118);
CHECK_OFFSET(s_loaded_scenario, marker_entries, 0x11c);
CHECK_OFFSET(s_loaded_scenario, equipment_count, 0x120);
CHECK_OFFSET(s_loaded_scenario, equipment_data, 0x124);
CHECK_OFFSET(s_loaded_scenario, equipment, 0x124);
CHECK_OFFSET(s_loaded_scenario, relocation_count, 0x130);
CHECK_OFFSET(s_loaded_scenario, relocations, 0x134);
CHECK_OFFSET(s_loaded_scenario, style_count, 0x150);
CHECK_OFFSET(s_loaded_scenario, styles, 0x154);
CHECK_OFFSET(s_loaded_scenario, group_count, 0x158);
CHECK_OFFSET(s_loaded_scenario, squad_groups, 0x15c);
CHECK_OFFSET(s_loaded_scenario, groups, 0x15c);
CHECK_OFFSET(s_loaded_scenario, squad_count, 0x160);
CHECK_OFFSET(s_loaded_scenario, squad_data, 0x164);
CHECK_OFFSET(s_loaded_scenario, squads, 0x164);
CHECK_OFFSET(s_loaded_scenario, squad_tree, 0x164);
CHECK_OFFSET(s_loaded_scenario, zone_count, 0x168);
CHECK_OFFSET(s_loaded_scenario, zones, 0x16c);
CHECK_OFFSET(s_loaded_scenario, firing_zones, 0x16c);
CHECK_OFFSET(s_loaded_scenario, candidate_zones, 0x16c);
CHECK_OFFSET(s_loaded_scenario, position_zones, 0x16c);
CHECK_OFFSET(s_loaded_scenario, character_count, 0x178);
CHECK_OFFSET(s_loaded_scenario, characters, 0x17c);
CHECK_OFFSET(s_loaded_scenario, character_references, 0x17c);
CHECK_OFFSET(s_loaded_scenario, script_string_size, 0x198);
CHECK_OFFSET(s_loaded_scenario, script_strings, 0x19c);
CHECK_OFFSET(s_loaded_scenario, script_count, 0x1b8);
CHECK_OFFSET(s_loaded_scenario, scripts, 0x1bc);
CHECK_OFFSET(s_loaded_scenario, script_data, 0x1bc);
CHECK_OFFSET(s_loaded_scenario, global_count, 0x1c0);
CHECK_OFFSET(s_loaded_scenario, global_data, 0x1c4);
CHECK_OFFSET(s_loaded_scenario, globals, 0x1c4);
CHECK_OFFSET(s_loaded_scenario, cutscene_flags, 0x1e4);
CHECK_OFFSET(s_loaded_scenario, hud_messages_tag_index, 0x20c);
CHECK_OFFSET(s_loaded_scenario, cutscene_titles, 0x1f4);
CHECK_OFFSET(s_loaded_scenario, title_strings_index, 0x204);
CHECK_OFFSET(s_loaded_scenario, structure_count, 0x210);
CHECK_OFFSET(s_loaded_scenario, structure_references, 0x214);
CHECK_OFFSET(s_loaded_scenario, structures, 0x214);
CHECK_OFFSET(s_loaded_scenario, order_count, 0x240);
CHECK_OFFSET(s_loaded_scenario, order_data, 0x244);
CHECK_OFFSET(s_loaded_scenario, orders, 0x244);
CHECK_OFFSET(s_loaded_scenario, lighting_parameters_index, 0x33c);
CHECK_OFFSET(s_loaded_scenario, subtitle_strings_index, 0x35c);
CHECK_OFFSET(s_loaded_scenario, reference_count, 0x378);
CHECK_OFFSET(s_loaded_scenario, references, 0x37c);
CHECK_OFFSET(s_loaded_scenario, reference_words, 0x37c);
CHECK_OFFSET(s_loaded_scenario, ai_dialogue_globals_count, 0x3b0);
CHECK_OFFSET(s_loaded_scenario, dialogue_tag_references, 0x3b4);
CHECK_OFFSET(s_loaded_scenario, filter_count, 0x3d0);
CHECK_OFFSET(s_loaded_scenario, filters, 0x3d4);


extern s_loaded_scenario *g_scenario;

/* A surface material, given as an index into the materials of the globals tag. The index lies at one place
   in the structure bsp and at another in the other tags (havok_surface_get_material_index). In the structure bsp
   the entry also names the shader of the surface and the axes along which that scrolls, or NONE. */
struct s_tag_block_entry
{
	byte unknown00[8];
	short bsp_material_index;
	short scroll_axes_index;
	byte unknown0c[4];
	union { short tag_material_index; long shader_tag_index; };
};

/* The baked lighting of a placed object, which object_match_baked_lighting finds by the object's placement.
   The subkey counts only for placement source 0. */
struct s_match_entry
{
	dword key;
	short subkey;
	byte object_type;
	byte placement_source;
	byte lighting[0x54];  /* an s_lighting_record */
};

struct s_sphere_plane_volume;
struct s_water_plane_view;
struct s_level_cluster;
struct s_material_shader_reference;
struct s_structure_instance_definition;
struct s_structure_geometry_instance;
struct s_structure_leaf;
struct s_structure_portal;
struct s_structure_triangle_reference;
struct s_surface_scroll_axes;
struct s_bsp3d;

/* The tag of the structure bsp that is loaded now, or null: the bsp and its clusters, portals, surfaces, instances and
   water, and the baked lighting of its objects. */
struct s_structure_bsp_tag
{
	byte unknown00[8];
	long checksum;
	byte unknown0c[4];
	s_tag_block_entry *entries;
	byte unknown14[4];
	s_bsp3d *bsp;
	byte unknown1c[0x2c - 0x1c];
	long leaf_count;
	s_structure_leaf *leaves;
	byte unknown34[0x50 - 0x34];
	s_structure_triangle_reference *triangle_references;
	byte unknown54[0x58 - 0x54];
	/* For each cluster a row of words with a bit for every cluster that may be seen from it */
	dword *cluster_visibility;
	long portal_count;
	s_structure_portal *portals;
	byte unknown64[4];
	byte *fog_planes;  /* s_bsp_fog_plane (structure_geometry.h) */
	byte unknown6c[0x8c - 0x6c];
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
	byte unknownbc[0x13c - 0xbc];
	s_structure_instance_definition *instance_definitions;
	long instance_count;
	s_structure_geometry_instance *instances;
	byte unknown148[0x214 - 0x148];
	long water_plane_count;
	s_water_plane_view *water_planes;
	byte unknown21c[0x22c - 0x21c];
	long count;
	s_match_entry *match_entries;
};

CHECK_SIZE(s_structure_bsp_tag, 0x234);
CHECK_OFFSET(s_structure_bsp_tag, bsp, 0x18);
CHECK_OFFSET(s_structure_bsp_tag, leaf_count, 0x2c);
CHECK_OFFSET(s_structure_bsp_tag, leaves, 0x30);
CHECK_OFFSET(s_structure_bsp_tag, triangle_references, 0x50);
CHECK_OFFSET(s_structure_bsp_tag, cluster_visibility, 0x58);
CHECK_OFFSET(s_structure_bsp_tag, scroll_axes_count, 0xb4);
CHECK_OFFSET(s_structure_bsp_tag, portal_count, 0x5c);
CHECK_OFFSET(s_structure_bsp_tag, portals, 0x60);
CHECK_OFFSET(s_structure_bsp_tag, weather_exclusion_count, 0x8c);
CHECK_OFFSET(s_structure_bsp_tag, weather_exclusions, 0x90);
CHECK_OFFSET(s_structure_bsp_tag, clusters, 0xa0);
CHECK_OFFSET(s_structure_bsp_tag, materials, 0xa8);
CHECK_OFFSET(s_structure_bsp_tag, sky_clusters, 0xb0);
CHECK_OFFSET(s_structure_bsp_tag, instance_definitions, 0x13c);
CHECK_OFFSET(s_structure_bsp_tag, instances, 0x144);
CHECK_OFFSET(s_structure_bsp_tag, water_plane_count, 0x214);
CHECK_OFFSET(s_structure_bsp_tag, checksum, 8);

extern s_structure_bsp_tag *g_loaded_level_section;

/* the distances of the near and the far plane from the camera */
struct s_range
{
	real lo;
	real hi;
};

extern s_range g_render_clip_distances;

/* Where the camera of a local user is and what it shows: an s_view_setup (camera_observer_motion.h) and what follows it. */
struct s_camera_observer_view
{
	point3f position;
	byte location[8];  /* an s_location (object_queries.h) */
	vector3f velocity;
	vector3f forward;
	vector3f up;
	real field_of_view;
	real aspect;
	real screen_shift_x;
	real screen_shift_y;
	/* how far the shift of the view on the screen moves the point one unit ahead of the camera */
	real deviation;
	real vertical_field_of_view;
	real field_of_view_ratio;
	byte unknown54[0xa0 - 0x54];
};
CHECK_SIZE(s_camera_observer_view, 0xa0);
CHECK_OFFSET(s_camera_observer_view, forward, 0x20);
CHECK_OFFSET(s_camera_observer_view, deviation, 0x48);

/* the camera of a local user; s_camera_observer_motion (camera_observer_motion.cpp) shows more of it */
struct s_camera_observer_state_view
{
	byte unknown00[0xb8];
	s_camera_observer_view state;
	byte unknown158[0x358 - 0x158];
};

extern s_camera_observer_state_view g_camera_observer_cameras[4];

/* Game results for 16 players. In game_results_object.h, game_results_get_player_view returns
   a view starting four bytes into a player record and extending four bytes past its end. */
struct s_game_results_appearance
{
	dword v[4];
};

struct s_game_results_player_record
{
	byte unknown00[4];
	byte active;
	byte unknown05[0x4f];
	s_game_results_appearance appearance;
	byte unknown64[0x2c];
	char team_index;
	byte unknown91[0xb];
	short matchmaking_level;
	byte unknown9e[6];
};

struct s_game_results_counter
{
	word value : 15;
	word flag : 1;
};

struct s_game_results_player_view
{
	byte active;
	byte unknown01;
	byte participant_identity[0xe];
	byte data[0x7c];
	char team_index;
	byte unknown8d[0x13];
	char standing;
	byte unknownA1;
	short score;
};

/* Every counted statistic of the game results. groups has 0x1b5 counters for each player: 45 statistics,
   the medals from 0x2d on, and from 0x4e on 8 for each category of damage. pairs counts how often each
   player killed and was killed by each other one, and counters has the 45 statistics of each team. */
struct s_game_results_counters
{
	union
	{
		s_game_results_counter all[0x2020];
		struct
		{
			s_game_results_counter groups[16][0x1b5];
			s_game_results_counter pairs[16][16][2];
			s_game_results_counter counters[16][0x2d];
		};
	};
};

struct s_game_results_player_records
{
	byte match_header[0x30];
	s_game_results_player_record entries[16];
	byte unknowna70[4];
};
CHECK_SIZE(s_game_results_player_records, 0xa74);

/* input_gamepad_state_initialize clears the four gamepads' settings and applies their defaults.
   It records which gamepads are connected at offsets 0x1b4 through 0x1b7 and sets byte 0x1b8. */
extern byte g_input_gamepad_globals[0x1bc];
#if GAME_BUILD
/* In the PC version this time is a part of the record, because input_gamepad_state_initialize clears both
   at once. The matching build keeps it apart, as the original's code for player_control_read_gamepad needs
   it so. */
#define g_input_gamepad_change_grace_start_time (*(dword *)(g_input_gamepad_globals + 0x1b0))
/* Five fields of the window manager (window_channels.h) that the game also reads and writes by their own
   addresses. In the PC version they lead into the manager, because separate globals would be second copies
   that it never sees. The matching build keeps them apart, because joining them moves the manager's data
   and changes code. */
class c_window_manager;
extern c_window_manager g_window_manager;
// A field, given by its address in the original, where the window manager starts at 0x54d598.
#define WINDOW_MANAGER_FIELD(type, address) (*(type *)((byte *)&g_window_manager + ((address) - 0x54d598)))
#define g_window_manager_shell_mode WINDOW_MANAGER_FIELD(char, 0x54d5a8)
#define g_window_manager_near_depth WINDOW_MANAGER_FIELD(real, 0x54d5ac)
#define g_window_manager_reference_depth WINDOW_MANAGER_FIELD(real, 0x54d5b0)
#define g_window_manager_far_depth WINDOW_MANAGER_FIELD(real, 0x54d5b4)
#define g_window_manager_time_ms WINDOW_MANAGER_FIELD(dword, 0x54d5b8)
#endif

/* a pitch range of a sound: its first permutation and their count */
struct s_permutation_set
{
	byte unknown00[8];
	short first_index;
	short count;
};

/* sound_choose_unused_permutation divides chance by 65535 to get the probability of skipping this
   permutation. In mirror mode it replaces probabilities of at least 0.5 with their complements. */
struct s_permutation_chance
{
	byte unknown00[2];
	word chance;
	byte unknown04[12];
};

/* The sound globals tag of the map. sets are the pitch ranges and chances the permutations. bits holds,
   packed, which permutations were used already. rate_limits has 0x1c bytes for each rate limit. */
struct s_sound_globals
{
	byte unknown00[0x24];
	s_permutation_set *sets;
	byte unknown28[4];
	s_permutation_chance *chances;
	byte unknown30[4];
	byte *platform_playbacks;
	byte unknown38[4];
	byte *bits;
	byte unknown40[0x4c - 0x40];
	byte *rate_limits;
};

extern s_sound_globals *g_sound_globals_definition;

/* the index of the loaded structure bsp in the scenario, or NONE */
extern short g_scenario_loaded_structure;

/* The physical memory (physical_memory_stages.h) is a stack of stages, each with its lowest address and its
   current top. Memory is taken from the top downward. */
#include "launch_stack_storage.h"

/* While g_network_time_is_fixed is set, the network code uses g_network_time_fixed_value as the current
   time in milliseconds, and else the system's clock. */
extern byte g_network_time_is_fixed;
extern long g_network_time_fixed_value;

/* the allocator that places pools inside the game state, and the pools of the cloths and of the widgets
   (antennas, cloths and liquids) of objects */
extern c_data_allocator *g_game_state_allocator;
extern s_record_pool *g_cloths;
extern s_record_pool *g_object_widgets;


extern s_record_pool *g_prop_trackings;

/* The start of a local player's slot, as other files read it; s_player_slot_view (player_slots.h) is the
   whole. The second base starts at 0x470, where the slot keeps its online user. */
struct s_player_slot_head
{
	dword flag0 : 1;
	dword flag1 : 1;
	dword flag2 : 1;
	dword flag3 : 1;
	dword signed_in : 1;
	dword is_live_user : 1;
	dword flag6 : 1;
	dword flag7 : 1;
	byte session_user_index[0x114 - 0x4];
	struct
	{
		dword unknown0 : 1;
		dword vibration_disabled : 1;
	} settings;
	byte unknown118[0x470 - 0x118];
};

struct s_player_slot_flags
{
	byte unknown00[8];
	byte flags;
};

struct s_player_slot : s_player_slot_head, s_player_slot_flags
{
	byte unknown479[0xc70 - 0x479];
};

/* an event that a controller sends to the menus (window_manager_dispatch_controller_event) */
struct s_controller_event
{
	long type;
	long controller;
	long value;
	short amount;
};

/* The slots and what belongs to them. player_slots_initialize clears all of it at once. */
struct s_player_slots_storage
{
	s_player_slot slots[4];
	s_controller_event events[4];   /* events that wait to be sent, one at each update */
	bool reconnect[4];              /* set for a controller that the player must be asked to plug in again */
	bool menu_input_blocked;
};
CHECK_SIZE(s_player_slots_storage, 0x3208);

/* In the code g_player_slots means the four slots and not the whole record. A file that defines the record
   has to #undef the name first. */
extern s_player_slots_storage g_player_slots;
#define g_player_slots (g_player_slots.slots)

// Both seeds advance by the same rule. The upper half of the result supplies the sample.
enum
{
	k_random_result_shift = 16,
	k_random_multiplier = 1664525,
	k_random_increment = 1013904223
};

/* The seeds of the random numbers. The game, its scripts and the behaviors of actors draw from
   deterministic_seed, which must stay the same on every machine. seed starts from the time and mostly
   serves sounds and effects. */
struct s_random_globals
{
	dword deterministic_seed;
	dword seed;
};

extern s_random_globals *g_random_seeds;

/* the unit vectors that random_unit_vector chooses from */
enum { k_random_unit_vector_count = 1026 };
extern vector3f g_random_unit_vector_table[k_random_unit_vector_count];

/* one bit for each of up to 512 portals that machines control, set while the portal is open */
struct s_machine_portal_mask
{
	byte unknown00[0x40];
};

extern s_machine_portal_mask *g_machine_portal_open_bits;

/* the pool of device groups (devices.cpp), 12 bytes each, whose values devices share */
struct s_device_group_globals
{
	s_record_pool *groups;
	bool initialized;
};

extern s_device_group_globals g_device_groups;

/* a firing position, given by two indices, which are NONE in g_firing_position_none */
struct s_reference
{
	short entry_index;
	short block_or_type;
};

/* What the behaviors of actors share (slot_handler.h). The results are what a behavior returns: none (-1)
   when it has ended or nothing was chosen, continue (-2) while it goes on, and abort (-3) when the group it
   belongs to should end too. While an actor decides, a behavior may run if it is not marked with the
   decision stamp, allows every state in g_actor_behavior_state_mask, and has its bit in
   g_actor_behavior_allowed_types. The running stamp marks the behaviors that an actor runs. */
extern short g_actor_behavior_result_none;
extern short g_actor_behavior_result_continue;
extern s_reference g_firing_position_none;
extern long g_actor_behavior_decision_stamp;
extern dword g_actor_behavior_state_mask;
extern dword g_actor_behavior_allowed_types[5];
extern long g_actor_behavior_running_stamp;
/* zeros; the network code compares an identifier with them to see whether it is absent */
extern byte g_network_empty_identifier[12];
extern short g_actor_behavior_result_abort;
extern s_record_pool *g_command_scripts;
extern s_record_pool *g_squads;
extern s_record_pool *g_joint_states;

struct s_ai_index_pair
{
	long unknown0;
	long unknown4;

	/* sets both to NONE, in one fill */
	void clear()
	{
		memset(this, NONE, sizeof(*this));
	}
};

// The dispatcher reads this as an s_ai_unit_event. Repeated impacts share a position.
struct s_ai_projectile_event
{
	short stimulus_kind;
	short sound_type;
	short sample_count;
	byte unknown06[2];
	point3f position;
	long creation_time;
};
CHECK_SIZE(s_ai_projectile_event, 0x18);
CHECK_OFFSET(s_ai_projectile_event, position, 0x8);
CHECK_OFFSET(s_ai_projectile_event, creation_time, 0x14);

// The oldest event is at head_index. The next insertion goes at tail_index.
enum { k_ai_projectile_event_count = 32 };

struct s_ai_projectile_event_history
{
	short head_index;
	short tail_index;
	s_ai_projectile_event events[k_ai_projectile_event_count];
};
CHECK_SIZE(s_ai_projectile_event_history, 0x304);

/* The state of the AI, 0x374 bytes in the game state (ai.cpp). Scripts set some of its flags. */
struct s_ai_globals
{
	bool enabled;
	bool active;
	bool was_enabled;
	union
	{
		byte unknown03[2];
		struct
		{
			byte searched_firing_positions;
			byte unknown04;
		};
	};
	byte unknown05;
	short path_wait_threshold;
	short longest_path_wait;
	byte path_update_used;
	byte unknown0b;
	short tracking_wait_threshold;
	short longest_tracking_wait;
	byte tracking_update_used;
	byte unknown11[3];
	long first_unassigned_actor_index;
	long maximum_clump_wait_count;
	real substitution_balance;
	bool vocalizations_enabled;
	byte unknown21;
	short vocalization_silence_ticks;
	s_ai_index_pair unknown24;
	s_ai_index_pair unknown2c;
	s_ai_index_pair unknown34;
	s_ai_projectile_event_history projectile_history;
	bool grenades_enabled;
	byte unknown341[0x364 - 0x341];
	long last_spawned_index;
	short sight_check_cursor;
	short awake_actor_count;
	long last_player_shot_time;
	long next_prop_reclaim_time;
};

CHECK_SIZE(s_ai_globals, 0x374);
CHECK_OFFSET(s_ai_globals, projectile_history.head_index, 0x3c);
CHECK_OFFSET(s_ai_globals, projectile_history.tail_index, 0x3e);
CHECK_OFFSET(s_ai_globals, projectile_history.events, 0x40);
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

extern s_ai_globals *g_ai_shared_state;

/* unit_index identifies the vehicle whose seat the AI reserves for the player. The timer starts at
   ten seconds when the player exits or five when an actor yields the seat. It counts down only
   while the player is away from the vehicle. */
struct s_ai_player
{
	long player_index;
	long unit_index;
	short reserved_seat_index;
	short seat_reservation_ticks;
	long last_shot_time;
	// Last hit the player dealt to a nonhostile unit in a seat.
	long last_nonhostile_seat_hit_time;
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

#if GAME_BUILD
#include "campaign_players.h"

/* A campaign on one screen can have a third and a fourth player. What the AI keeps about them stands at the end of the
   saved memory, behind all its blocks: a saved game is only taken while every block has its old size. */
extern s_ai_player *g_extra_ai_player_records;

/* No larger than the original's pointer: another variable follows it at once in the console's memory. */
struct s_ai_player_records
{
	s_ai_player *first_two;

	s_ai_player &operator[](long index) const { return index < 2 ? first_two[index] : g_extra_ai_player_records[index - 2]; }
};

#define MAXIMUM_AI_PLAYERS campaign_ai_player_count()

extern s_ai_player_records g_ai_player_records;
#else
#define MAXIMUM_AI_PLAYERS 2

extern s_ai_player *g_ai_player_records;
#endif

/* the sets of firing points that are made while the game runs (dynamic_firing_points.cpp), and the
   vocalizations of the actors */
extern s_record_pool *g_ai_dynamic_firing_points;
extern s_record_pool *g_vocalization_records;

/* an allocator that is backed by virtual memory; many pools outside the game state use it */
extern c_data_allocator *g_memory_virtual_allocator;

/* The memory that Havok gets in the scratch buffers of the AI when its own runs out (havok_memory_pools.h).
   It is null while the AI uses the buffers itself. */
class c_havok_fixed_memory;
extern c_havok_fixed_memory *g_havok_scratch_pool;

/* The Havok components (havok_components.cpp), which join objects to their physics bodies, up to 512, and
   the number of objects that have one, a part of the saved game. g_havok_components_enabled is false while
   there is no bsp or the game is saved or loaded; the limit is then checked with the number of objects. */
extern s_record_pool *g_havok_components;
extern long *g_havok_object_count;
extern bool g_havok_components_enabled;

/* the language of the game's text, or NONE until it is first asked for (main_map_resources.cpp) */
extern long g_game_language;

/* The first is set when an update could not be queued or applied, so that the next frame halts the
   simulation. The second is set once it is halted. */
extern byte g_simulation_halt_requested;
extern byte g_simulation_halted;

/* Save and load callbacks run in table order. */
enum
{
	k_first_before_load_callback = 5,
	k_first_after_load_callback = 10,
	k_game_state_module_callback_count = 30
};
typedef void (__stdcall *game_module_proc)(dword);
extern game_module_proc g_game_state_module_callback_table[k_game_state_module_callback_count];

/* The state of the transport layer (transport.cpp), with the functions that the network modules register
   for its startup, shutdown and reset. Each is called with the context it was registered with. */
typedef void (__stdcall *transport_transition_function)(void *context);
struct s_transport_globals
{
	bool initialized;
	bool started;
	bool link_up;
	byte unknown03;
	long transition_function_count;
	transport_transition_function initialization_callbacks[8];
	transport_transition_function shutdown_functions[8];
	transport_transition_function reset_functions[8];
	void *contexts[8];
};
extern s_transport_globals g_transport_globals;
struct s_network_session_state_view;

/* The effects that change what a player sees and feels: the fade of the screen, the flash of color, the
   kick and the shake of the camera, and the rumble (camera_effects.cpp, gamepad_rumble.cpp). */
/* red, green and blue are the i, j and k of rgb */
struct s_screen_flash_color
{
	real alpha;
	vector3f rgb;
};

/* A flash of the screen. curve is that of its fade (curve_evaluate_transition). */
struct s_screen_flash_request
{
	short type;
	short priority;
	real duration;
	short curve;
	byte unknown0a[2];
	real amount;
	s_screen_flash_color color;
};

/* A kick of the camera. */
struct s_camera_kick_settings
{
	real duration;	/* in seconds, in ticks while the kick runs */
	short fade_curve;
	byte unknown06[2];
	real angle;
	real distance;	/* along the direction of the kick */
	/* the bounds of the random offset to the side */
	real smallest_offset;
	real largest_offset;
};
CHECK_SIZE(s_camera_kick_settings, 0x18);

/* A shake of the camera. */
struct s_camera_shake_settings
{
	union
	{
		real values[7];
		struct
		{
			real duration;	/* in seconds */
			short fade_curve;
			byte unknown06[2];
			real distance;
			real angle;
			short wave_curve;
			byte unknown12[2];
			real wave_period;	/* in seconds */
			real wave_share;	/* how much of the strength follows the wave, 0 to 1 */
		};
	};
};
CHECK_SIZE(s_camera_shake_settings, 0x1c);

/* the lights of the HUD that show from where damage came */
enum e_damage_indicator
{
	_damage_indicator_above = 0,
	_damage_indicator_left,
	_damage_indicator_below,
	_damage_indicator_right,
	k_damage_indicator_count
};

/* The effects of one local player. The damage indicators go dark in a quarter of a second. */
struct s_player_camera_effects
{
	vector3f kick_direction;
	vector3f kick_side_offset;
	s_screen_flash_request flash;
	s_camera_kick_settings kick;
	s_camera_shake_settings shake;
	/* A shake that goes out with its rumble, over shake_fade_ticks. Nothing starts one. */
	real fading_left_motor;
	real fading_right_motor;
	real fading_distance;
	real fading_angle;
	short shake_fade_ticks;
	short flash_ticks;
	short kick_ticks;
	short shake_ticks;
	byte damage_indicators[k_damage_indicator_count];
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
	/* where the last damage came from, in the space of the player's view */
	real damage_direction_side;
	real damage_direction_up;
	real damage_direction_forward;
	real shake_priority;
	real kick_priority;
};

/* The fade of the whole screen and the shake that scripts start. duration is in ticks, NONE when there is
   no fade. reverse is set for a fade to the color, and not for one back from it. */
struct s_camera_effects_globals
{
	long start_time;
	short duration;
	bool reverse;
	byte unknown07;
	/* the shake that scripts start: how far it moves and turns the camera (yaw, pitch and roll), and its strength,
	   which is a real */
	point3f shake_distance;
	real shake_angles[3];
	long shake_strength;
	short remaining_fade_ticks;
	short fade_duration_ticks;
	union
	{
		dword flags;
		struct
		{
			dword is_shake_active : 1;
			dword is_fading_out : 1;
			dword : 30;
		};
	};
	long time2c;
	s_player_camera_effects slots[4];
};

enum { k_rumble_effect_slot_count = 8 };

// A free slot has NONE for both the damage tag and its response index.
struct s_active_rumble_effect
{
	long definition_index;
	long effect_index;
	real scale;
};

struct s_player_rumble_state
{
	s_active_rumble_effect items[k_rumble_effect_slot_count];
	real timers[k_rumble_effect_slot_count];
	real base_left_motor;
	real base_right_motor;
};

/* the rumble of each local player, and the motor levels of the shake that all of them feel */
struct s_rumble_globals
{
	s_player_rumble_state entries[k_local_player_limit];
	real shake_left_motor;
	real shake_right_motor;
	real shake_scale;
};

extern s_camera_effects_globals *g_camera_effects_globals;
extern s_rumble_globals *g_rumble_state;
/* The color of the screen fade. While g_screen_fade_uses_scenario_color is set, the fade is white or black
   instead, by a flag of the scenario. */
extern point3f g_screen_fade_color;
extern byte g_screen_fade_uses_scenario_color;

/* what a player can do, one bit each, as scripts ask for it and block it */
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
	dword bit14 : 1;
	dword bit15 : 1;
	dword bit16 : 1;
	dword bit17 : 1;
	dword has_pressed_start : 1;
	dword has_pressed_back : 1;
	dword has_toggled_flashlight : 1;
	dword forces_upward_look : 1;
	dword forces_downward_look : 1;
	dword was_stick_pushed_up : 1;
	dword was_stick_pushed_down : 1;
	dword : 7;
};

/* the direction that a view faces */
struct s_view_angles
{
	real yaw;
	real pitch;
};

struct s_player_control_view
{
	byte unknown00[0x10];
	union
	{
		struct
		{
			real yaw;
			real pitch;
		};
		s_view_angles angles;
	};
	byte unknown18[0x2e - 0x18];
	short desired_zoom_level;  /* or NONE */
	byte unknown30[0x89 - 0x30];
	bool is_zoom_held;
	byte unknown8a[0x94 - 0x8a];
};

/* The control state of the local players (player_control_view.cpp). action_mask notes what the players do,
   for scripts to ask about, and suppression_mask blocks it. An interaction, a confirm or a cancel in
   input_lock_mask stays blocked until its button is let go. */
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
		s_player_control_flags bitsc;
	};
	dword look_restrictions;
	s_player_control_view entries[4];
};

extern s_player_control_globals_view *g_player_control_globals;

/* white and black, as three reals for red, green and blue */
extern point3f *g_color_rgb_white;
extern point3f *g_color_rgb_black;

/* the open session search, the session last seen, and the presence that was published (session_lobby.cpp) */
struct s_peer_list_globals
{
	bool active;
	/* the session id and the membership value that the players' properties were last refreshed for */
	bool has_cached_membership;
	byte session_id[8];
	byte unknown0a[2];
	long membership_value;
	/* the presence state that was published last, its minutes, and when it began */
	long presence_state;
	short presence_minutes;
	short unknown16;
	dword presence_start_time;
	/* Choosing to leave suppresses the lost session dialog until the lobby state is cleared. */
	bool leave_was_chosen;
	bool session_booted; /* set when a session is left that had been booted (session_states.cpp) */
	byte unknown1e[0x20 - 0x1e];
};

extern s_peer_list_globals g_session_lobby_state;

/* opaque white */
extern color4f const *g_color_argb_white;

/* how the text drawing code draws the next text (text_layout.cpp) */
struct s_draw_string_globals
{
	long font;
	dword flags; /* bit 0: wrap lines only where breaking is allowed */
	long style;
	long justification;
	color4f color;
	bool shadow;
	byte unknown21[3];
	color4f drop_shadow_tint;
	/* moves the four vertices of each character; it gets the parameter below (hud_prompt_on_quad_draw) */
	bool (__stdcall *vertex_proc)(real *vertices, long parameter);
	long vertex_proc_parameter;
	short tab_stop_count;
	short tab_stops[16];
	short first_line_indent;
	short hanging_indent;
	short unknown62;
};

extern s_draw_string_globals g_text_draw_state;

/* The lightmap tag of the loaded structure bsp, or null when it has none. */
struct s_lightmap_resources_view;
struct s_level_lightmap;
struct s_lightmap_tag_view
{
	byte unknown00[0x34];
	real sample_cycle_length;
	byte unknown38[0x80 - 0x38];
	long count;
	union
	{
		s_lightmap_resources_view *bsp;
		s_level_lightmap *lighting;
	};
};

CHECK_SIZE(s_lightmap_tag_view, 0x88);
CHECK_OFFSET(s_lightmap_tag_view, sample_cycle_length, 0x34);
CHECK_OFFSET(s_lightmap_tag_view, count, 0x80);
CHECK_OFFSET(s_lightmap_tag_view, lighting, 0x84);

extern s_lightmap_tag_view *g_level_baked_lighting;

/* the status message that a local user sees: its type, and its definition in the multiplayer
   globals or NONE */
struct s_local_engine_player
{
	long notice_type;
	union
	{
		byte unknown04[8];
		struct
		{
			long value04;  // Cleared whenever the notice changes.
			long notice_definition_index;
		};
	};
};

/* What the multiplayer game keeps for each local user. timers counts the ticks that the scoreboard has been
   opening, up to a quarter of a second, and back down as it closes. talking_frames counts for how many
   ticks in a row each player has been heard talking. */
struct s_local_engine_state
{
	byte timers[4];
	byte round_end_updates;
	byte unknown05[3];
	real scoreboard_scroll[4];
	s_local_engine_player players[4];
	short talking_frames[4][16];
};

CHECK_OFFSET(s_local_engine_state, round_end_updates, 4);
CHECK_OFFSET(s_local_engine_state, scoreboard_scroll, 8);
CHECK_OFFSET(s_local_engine_state, talking_frames, 0x48);
CHECK_SIZE(s_local_engine_state, 0xc8);

extern s_local_engine_state g_game_engine_local_state;

/* Who hears whom (network_voice.cpp); each mask has one bit for a player. By listener, the speaker and the
   headset masks have the talkers heard through each of the two. By talker, the proximity, radio and dead
   masks have the players that the voice goes to: those nearby, those reached by radio, and the other dead
   for a dead player. */
struct s_voice_player_settings
{
	bool initialized;
	byte unknown01[3];
	long proximity_masks[16];
	long radio_recipient_masks[16];
	long dead_recipient_masks[16];
	long routed_talker_mask;
	long speaker_talker_masks[16];
	long headset_talker_masks[16];
	long last_radio_time[16];
	long distance_volume;
	long directional_volume;
	bool uses_linear_gain;
	byte unknown191[3];
	long talk_start_time[16];
	long last_talk_time[16];
};

struct s_voice_routing
{
	bool enabled;
	byte unknown01[3];
	s_voice_player_settings settings;
};

extern s_voice_routing g_voice_routing;

extern s_record_pool *g_prop_references;
extern s_record_pool *g_props;

extern char const g_map_introduction_path_literal[];
extern char const g_map_campaign_shared_path_literal[];
extern char const g_map_shared_path_literal[];
extern real const g_real_math_two_pi;
extern real const g_visibility_byte_fraction_scale;
extern real const g_placement_default_leaf_radius;
extern real const g_math_degrees_to_radians;
extern real const g_placement_default_search_radius;
extern real const g_particle_immediate_impact_fraction;
extern real const g_player_look_pitch_threshold;
extern real const g_unit_animation_weight_scale;
extern real const g_havok_mass_ratio_floor;
extern real const g_view_fallback_horizontal_fov;
extern real const g_character_flight_rest_threshold;

#endif
