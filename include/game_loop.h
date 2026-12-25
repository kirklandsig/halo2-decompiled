/* Views of shared data for the update of the game (src/game_loop.cpp): the options of the running game, the
   players, the scenario, the clusters of the map and the input of a tick. */

#ifndef GAME_LOOP_H
#define GAME_LOOP_H

#include "base_definitions.h"
#include "globals.h"
#include "object_queries.h"
#include <stddef.h>

/* The kind of game that runs (g_current_game_options->state). The main menu is a game too. */
enum e_game_loop_state
{
	_game_state_campaign = 1,
	_game_state_multiplayer = 2,
	_game_loop_state_main_menu = 3
};

/* The difficulty in a campaign, from 0 for easy to 3 for legendary; 0 in other games. */
__forceinline short game_options_difficulty(s_game_options_view const *options)
{
	return options->state == _game_state_campaign ? options->difficulty : 0;
}

/* What scripts ask the game to keep active besides the surroundings of the players
   (g_current_game_options->focus_type): the clusters seen from an object or from a chosen cluster. */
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
typedef char assert_game_loop_tick_timer_elapsed[(offsetof(s_game_loop_tick_timer, elapsed_seconds) == 0x4) ? 1 : -1];
typedef char assert_game_loop_tick_timer_ticks[(offsetof(s_game_loop_tick_timer, ticks_left) == 0x14) ? 1 : -1];
typedef char assert_game_loop_tick_timer_size[(sizeof(s_game_loop_tick_timer) == 0x18) ? 1 : -1];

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
typedef char assert_game_cluster_bsp_visibility[(offsetof(s_game_cluster_bsp, cluster_visibility) == 0x58) ? 1 : -1];
typedef char assert_game_cluster_bsp_size[(sizeof(s_game_cluster_bsp) == 0xa0) ? 1 : -1];

/* The revert countdown reads these flags from g_local_player_assignments. players_update_dead_flags
   counts a player as dead only with no unit and bit 3 of the player flags clear. The first flag means
   all players are dead and the second means at least one is dead. */
struct s_game_players_view
{
	byte unknown00[4];
	bool revert_requested;
	bool revert_requested_flag134;
	byte unknown06[0xc - 0x6];
	long local_player_indices[4];
};
typedef char assert_game_players_view_requested[(offsetof(s_game_players_view, revert_requested) == 0x4) ? 1 : -1];
typedef char assert_game_players_view_indices[(offsetof(s_game_players_view, local_player_indices) == 0xc) ? 1 : -1];
typedef char assert_game_players_view_size[(sizeof(s_game_players_view) == 0x1c) ? 1 : -1];

/* The start of the camera of a local player (the state in g_camera_observer_cameras): where it is on the
   map. */
struct s_game_local_player_location
{
	point3f position;
	s_location location;
};
typedef char assert_game_local_player_location_cluster[(offsetof(s_game_local_player_location, location.cluster_index) == 0x10) ? 1 : -1];

/* A camera point of the scenario. */
struct s_scenario_point
{
	byte unknown00[0x28];
	point3f position;
	byte unknown34[0xc];
};
typedef char assert_scenario_point_size[(sizeof(s_scenario_point) == 0x40) ? 1 : -1];

/* The scenario (g_scenario), as the focus reads it. */
struct s_scenario_points_view
{
	byte unknown00[0x1ec];
	s_scenario_point *points;
};
typedef char assert_scenario_points_view_points[(offsetof(s_scenario_points_view, points) == 0x1ec) ? 1 : -1];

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
typedef char assert_object_location_view_location[(offsetof(s_object_location_view, location) == 0x28) ? 1 : -1];

/* An element of g_object_headers. */
struct s_object_header_location_view
{
	byte unknown00[8];
	s_object_location_view *object;
};
typedef char assert_object_header_location_view_size[(sizeof(s_object_header_location_view) == 0xc) ? 1 : -1];

/* The input of a tick (s_simulation_block_data), as game_random_seed_stir reads it. controller_mask has a
   bit for each player with input. x and y are the yaw and pitch that the player faces, from the 0x5c bytes
   of the player's action. */
struct s_game_input_view
{
	byte unknown00[8];
	dword controller_mask;
	byte unknown0c[4];
	struct
	{
		real x;
		real y;
		byte unknown08[0x54];
	} controllers[16];
};
typedef char assert_game_input_view_size[(sizeof(s_game_input_view) == 0x10 + 16 * 0x5c) ? 1 : -1];

/* After the frame's ticks, advances contrails, decals and looping sounds by the elapsed game time and
   reconfigures the graphics device if its settings changed. With zero elapsed time, only
   effects_advance_frame runs. */
void __fastcall game_loop_frame_update(real seconds);

/* Runs the ticks of a frame. A request to the main loop stops them early; the time of the ticks that did
   not run is then taken off elapsed_seconds. */
void __fastcall game_loop_run_ticks(long tick_count, real *elapsed_seconds);

/* Applies and distributes the tick update even when the first byte after the tick number is zero. */
void __fastcall game_loop_tick(void);

/* Whether this is a cooperative campaign. */
bool __fastcall game_has_two_players();

/* Whether the game runs over the network (modes 2 to 5). */
bool __fastcall game_mode_uses_network();

bool __fastcall game_is_distributed_client();

/* Whether this machine decides the outcome of events: every machine but a client in mode 4. */
bool __fastcall game_decides_own_outcomes();

/* Whether a dead player may come back while a teammate lives. Not on legendary (3), and not in a campaign
   with modifier 11 on. */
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

/* Limits how many fallen bodies move at once: with more than 8 players none may start. Else a body of type
   0 may start while fewer than three move, and one of type 1 while fewer than two do. */
bool __fastcall game_can_start_ragdoll(long type);

/* Skips two whitespace-separated words in d:\launch.txt and the whitespace after them. Wakes the script
   named by the following text up to a tab or line ending, if found. */
void __fastcall game_launch_file_wake_script(void);

#endif
