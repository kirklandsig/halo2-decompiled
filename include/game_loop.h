/* Views of shared data for the update of the game (src/game_loop.cpp): the options of the running game, the
   players, the scenario, the clusters of the map and the input of a tick. */

#ifndef GAME_LOOP_H
#define GAME_LOOP_H

#include "base_definitions.h"
#include "globals.h"
#include "object_queries.h"
#include "layout_checks.h"

/* The kind of game that runs (g_current_game->game_type). The main menu is a game too. */
enum e_game_loop_state
{
	_game_state_campaign = 1,
	_game_state_multiplayer = 2,
	_game_loop_state_main_menu = 3
};

enum
{
	_simulation_local = 1,
	_simulation_synchronous_client = 2,
	_simulation_synchronous_authority = 3,
	_simulation_distributed_client = 4,
	_simulation_distributed_authority = 5,
	k_first_network_simulation_mode = _simulation_synchronous_client,
	k_last_network_simulation_mode = _simulation_distributed_authority,
	_game_difficulty_easy = 0,
	_game_difficulty_normal = 1,
	_game_difficulty_heroic = 2,
	_game_difficulty_legendary = 3,
	k_game_difficulty_count = 4
};

/* Outside the campaign, queries return the lowest difficulty. */
__forceinline short game_options_difficulty(s_current_game const *options)
{
	return options->game_type == _game_state_campaign ? options->difficulty : _game_difficulty_easy;
}

/* What scripts ask the game to keep active besides the surroundings of the players
   (g_current_game->focus_type): the clusters seen from an object or from a chosen cluster. */
enum e_game_focus
{
	_game_focus_none = 0,
	_game_focus_object,
	_game_focus_cluster
};

/* The length of the countdowns, and how long before the end of the second one the sounds fade out. */
#define k_game_revert_countdown_seconds 5.0f
#define k_game_finish_countdown_seconds 7.0f
#define k_game_finish_sound_fade_seconds 2.0f

/* The part of the scripted camera's state (g_camera_scripting_globals) that each tick moves on: the seconds
   since the field of view began to change, and the ticks left of the camera's movement. */
struct s_game_loop_tick_timer
{
	byte unknown00[4];
	real elapsed_seconds;
	byte unknown08[0x14 - 0x8];
	long ticks_left;
};
CHECK_OFFSET(s_game_loop_tick_timer, elapsed_seconds, 0x4);
CHECK_OFFSET(s_game_loop_tick_timer, ticks_left, 0x14);
CHECK_SIZE(s_game_loop_tick_timer, 0x18);

/* The loaded part of the map (g_loaded_level_section), as the cluster masks read it. cluster_visibility has
   a row of (cluster_count + 31) / 32 dwords for each cluster, with a bit for each cluster that can be seen
   from it. */
struct s_game_cluster_bsp
{
	byte unknown00[0x58];
	dword *cluster_visibility;
	byte unknown5c[0x9c - 0x5c];
	long cluster_count;
};
CHECK_OFFSET(s_game_cluster_bsp, cluster_visibility, 0x58);
CHECK_SIZE(s_game_cluster_bsp, 0xa0);

/* The revert countdown reads these flags from g_local_player_assignments. players_update_dead_flags
   counts a player as dead only with no unit and bit 3 of the player flags clear. The first flag means
   all players are dead and the second means at least one is dead. */
struct s_game_players_view
{
	byte unknown00[4];
	bool every_player_is_dead;
	bool any_player_dead;
	byte unknown06[0xc - 0x6];
	long local_player_indices[4];
};
CHECK_OFFSET(s_game_players_view, every_player_is_dead, 0x4);
CHECK_OFFSET(s_game_players_view, local_player_indices, 0xc);
CHECK_SIZE(s_game_players_view, 0x1c);

/* The start of the camera of a local player (the state in g_camera_observer_cameras): where it is on the
   map. */
struct s_game_local_player_location
{
	point3f position;
	s_location location;
};
CHECK_OFFSET(s_game_local_player_location, location.cluster_index, 0x10);

/* A camera point of the scenario. */
struct s_scenario_point
{
	byte unknown00[0x28];
	point3f position;
	byte unknown34[0xc];
};
CHECK_SIZE(s_scenario_point, 0x40);

/* The scenario (g_scenario), as the focus reads it. */
struct s_scenario_points_view
{
	byte unknown00[0x1ec];
	s_scenario_point *points;
};
CHECK_OFFSET(s_scenario_points_view, points, 0x1ec);

/* An object up to its location, which is valid only with has_location. */
struct s_object_location_view
{
	byte unknown00[4];
	dword : 8;
	dword has_location : 1;
	dword : 23;
	byte unknown08[0x20];
	s_location location;
};
CHECK_OFFSET(s_object_location_view, location, 0x28);

/* Effects advance even on a frame with no game time. */
void __fastcall game_loop_frame_update(real seconds);

/* Subtract the time of any ticks skipped for a pending main loop request. */
void __fastcall game_loop_run_ticks(long tick_count, real *elapsed_seconds);

/* A paused tick still applies and distributes the simulation update. */
void __fastcall game_loop_tick(void);

bool __fastcall game_is_cooperative();
bool __fastcall game_mode_uses_network();
bool __fastcall game_is_distributed_client();
bool __fastcall game_decides_own_outcomes();
bool __fastcall game_allows_cooperative_respawn();

/* Starts or stops the countdown of five seconds to a return to the last checkpoint (main_perform_revert).
   Does nothing if the countdown is already in that state. */
void __fastcall game_revert_countdown_set(bool start);

/* Starts the countdown of seven seconds to the end of a multiplayer game, once. */
void __fastcall game_finish_countdown_start();

/* Whether the countdown to the end of the game has started and run out. */
bool __fastcall game_finish_countdown_done();

/* Focuses the game on the cluster that holds a camera point of the scenario. NONE, or a point outside the
   map, ends the focus. */
void __fastcall game_focus_point_set(short point_index);

/* bipeds.cpp passes !held. Only a held biped can take the last ragdoll slot. */
bool __fastcall game_can_start_ragdoll(long is_not_held);

/* Skips two whitespace-separated words in d:\launch.txt and the whitespace after them. Wakes the script
   named by the following text up to a tab or line ending, if found. */
void __fastcall game_launch_file_wake_script(void);

#endif
