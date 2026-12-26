/* Each frame runs the simulation ticks due, then updates the picture and effects.
   The game decides which parts of the map stay active and when to revert or end the match. */

#ifndef GAME_LOOP_H
#define GAME_LOOP_H

#include "base_definitions.h"
#include "globals.h"
#include "object_queries.h"
#include "layout_checks.h"

/* The session chooses the simulation mode. The host takes the authority role. */
enum
{
	_simulation_local = 1,
	_simulation_synchronous_client = 2,
	_simulation_synchronous_authority = 3,
	_simulation_distributed_client = 4,
	_simulation_distributed_authority = 5,
	k_first_network_simulation_mode = _simulation_synchronous_client,
	k_last_network_simulation_mode = _simulation_distributed_authority,

	/* Campaign difficulty, in increasing order. */
	_game_difficulty_easy = 0,
	_game_difficulty_normal = 1,
	_game_difficulty_heroic = 2,
	_game_difficulty_legendary = 3,
	k_game_difficulty_count = 4
};

/* A script can keep extra clusters active by choosing a viewpoint. An attached object uses its root's cluster. */
enum e_game_focus
{
	_game_focus_none = 0,
	_game_focus_object,
	_game_focus_cluster
};

/* The campaign counts down to a revert. Multiplayer counts down to the end of the match. */
#define k_game_revert_countdown_seconds 5.0f
#define k_game_finish_countdown_seconds 7.0f
#define k_game_finish_sound_fade_seconds 2.0f

/* The tick loop advances these two timers in g_camera_scripting_globals. Pans use a separate clock. */
struct s_game_loop_tick_timer
{
	byte camera_mode_bytes[4]; /* enable flag, command flag and mode in s_camera_scripting_storage */
	real elapsed_seconds; /* since the field of view began changing */
	/* Duration in seconds and starting and target angles in radians. A zero target selects the default. */
	byte field_of_view_change[0x14 - 0x8];
	long ticks_left; /* point transition or animation, stops at zero */
};
CHECK_OFFSET(s_game_loop_tick_timer, elapsed_seconds, 0x4);
CHECK_OFFSET(s_game_loop_tick_timer, ticks_left, 0x14);
CHECK_SIZE(s_game_loop_tick_timer, 0x18);

/* The loaded structure BSP keeps one visibility row per cluster. Each bit marks a cluster that may be
   visible from there. Each row starts on a dword boundary. */
struct s_game_cluster_bsp
{
	byte unknown00[0x58];
	dword *cluster_visibility;
	byte unknown5c[0x9c - 0x5c];
	long cluster_count;
};
CHECK_OFFSET(s_game_cluster_bsp, cluster_visibility, 0x58);
CHECK_SIZE(s_game_cluster_bsp, 0xa0);

/* players_update_dead_flags records deaths in g_local_player_assignments for the revert countdown.
   Players awaiting their first spawn count as alive. In the port a unit kept for later affects neither flag. */
struct s_game_players_view
{
	byte player_count_bytes[sizeof(long)]; /* s_players_globals::player_count */
	bool every_player_is_dead;
	bool any_player_dead;
	byte unknown06[0xc - 0x6];
	long local_player_indices[k_local_player_limit]; /* player index by local user, or NONE */
};
CHECK_OFFSET(s_game_players_view, every_player_is_dead, 0x4);
CHECK_OFFSET(s_game_players_view, any_player_dead, 0x5);
CHECK_OFFSET(s_game_players_view, local_player_indices, 0xc);
CHECK_SIZE(s_game_players_view, 0x1c);

/* The menu uses the first occupied local user's camera in g_camera_observer_cameras to find visible clusters. */
struct s_game_local_player_location
{
	point3f position;
	s_location location;
};
CHECK_OFFSET(s_game_local_player_location, location.cluster_index, 0x10);

/* The scripted focus reads the root object's location from the object pool only when has_location is set. */
struct s_object_location_view
{
	byte definition_index_bytes[sizeof(long)]; /* s_object_common_datum::definition_index */
	dword : 8;
	dword has_location : 1; /* _object_in_clusters_bit. The cluster index can still be NONE. */
	dword : 23;
	byte unknown08[0x20];
	s_location location;
};
CHECK_OFFSET(s_object_location_view, location, 0x28);

/* Outside the campaign, queries return the lowest difficulty. */
__forceinline short game_options_difficulty(s_current_game const *options)
{
	return options->game_type == _game_state_campaign ? options->difficulty : _game_difficulty_easy;
}

/* Updates the frame using elapsed game time. Even at zero seconds, effects receive a frame update. */
void __fastcall game_loop_frame_update(real seconds);

/* Runs up to tick_count ticks. A pending main loop request cuts the run short.
   In that case, subtracts skipped time from *elapsed_seconds down to zero, or clears it if no tick ran. */
void __fastcall game_loop_run_ticks(long tick_count, real *elapsed_seconds);

/* Applies and distributes one simulation update. Only a running tick advances the world and clock. */
void __fastcall game_loop_tick(void);

/* True only for a cooperative campaign. */
bool __fastcall game_is_cooperative();

/* Both clients and hosts use the network in synchronous and distributed play. */
bool __fastcall game_mode_uses_network();
bool __fastcall game_is_distributed_client();

/* Only a distributed client leaves event outcomes to the host. */
bool __fastcall game_decides_own_outcomes();

/* False in a campaign on Legendary or with cooperative respawns disabled by a modifier.
   In either case one death in co-op starts the revert countdown. Distributed clients leave it to the host.
   Returns true outside the campaign. */
bool __fastcall game_allows_cooperative_respawn();

/* Starts or cancels the five-second countdown to a checkpoint revert. Only a new start counts
   toward switching to the older checkpoint. Repeating the same request has no effect. */
void __fastcall game_revert_countdown_set(bool start);

/* Starts the seven-second countdown to the end of the match. Further calls leave the deadline alone. */
void __fastcall game_finish_countdown_start();

/* Whether the countdown to the end of the game has started and run out. */
bool __fastcall game_finish_countdown_done();

/* Keeps clusters visible from the given scenario camera point active. Pass a valid point index or NONE.
   NONE or a point outside all clusters clears the focus. */
void __fastcall game_focus_point_set(short point_index);

/* Allows up to three active ragdolls in games with at most eight players still present.
   Pass 0 for a biped hit in a lethal region whose ragdoll has not been delayed, or 1 otherwise.
   Only the first case can take the last slot. */
bool __fastcall game_can_start_ragdoll(long is_not_held);

/* Skips two whitespace-separated words in d:\launch.txt and the whitespace after them. Wakes the script
   named by the following text up to a tab or line ending, if found. */
void __fastcall game_launch_file_wake_script(void);

#endif
