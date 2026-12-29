/* Runs the simulation ticks due each frame, then advances the effects and looping sounds.
   The game decides which parts of the map stay active and when to revert or end the match.
   This header also covers simulation roles, campaign rules, ragdoll limits and the script
   named in the launch file. */

#ifndef GAME_LOOP_H
#define GAME_LOOP_H

#include "base_definitions.h"
#include "globals.h"
#include "object_queries.h"
#include "layout_checks.h"

/* The simulation mode tells how the machines of a game share the simulation and which part this machine has.
   The session chooses the mode. The host takes the authority role.
   In synchronous play the host sends the tick update to clients. In distributed play
   it sends player and actor controls and distributes changes to individual entities. */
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

/* A script can choose a viewpoint to keep extra regions of the map, called clusters, active.
   An attached object uses its root's cluster. */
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

/* The start of the player globals, with the two flags for the revert countdown. No code uses this view.
   game_revert_countdown_update reads the flags through s_local_player_assignments in globals.h.
   players_update_dead_flags records deaths in g_local_player_assignments. Players awaiting their first spawn
   count as alive. In the port a player with only a kept unit, saved for a later spawn, changes neither flag. */
struct s_game_players_view
{
	byte player_count_bytes[sizeof(long)]; /* s_players_globals::player_count */
	bool every_player_is_dead;
	bool any_player_dead;
	byte control_and_user_count_bytes[0xc - 0x6]; /* control_disabled through bound_gamepad_count */
	long local_player_indices[k_local_player_limit]; /* player index by local user, or NONE */
};
CHECK_OFFSET(s_game_players_view, every_player_is_dead, 0x4);
CHECK_OFFSET(s_game_players_view, any_player_dead, 0x5);
CHECK_OFFSET(s_game_players_view, local_player_indices, 0xc);
CHECK_SIZE(s_game_players_view, 0x1c);

/* A camera's position and its location in the level. No code uses this record.
   The menu uses the first occupied local user's camera in g_camera_observer_cameras to find visible clusters.
   game_visible_clusters_get reads that camera through s_view_setup in camera_observer_motion.h. */
struct s_game_local_player_location
{
	point3f position;
	s_location location;
};
CHECK_OFFSET(s_game_local_player_location, location.cluster_index, 0x10);

/* The scripted focus reads the root object's location from the object pool only when is_in_clusters is set. */
struct s_object_location_view
{
	byte definition_index_bytes[sizeof(long)]; /* s_object_common_datum::definition_index */
	dword : 8;
	dword is_in_clusters : 1; /* _object_in_clusters_bit. The cluster index can still be NONE. */
	dword : 23;
	byte fields_before_location[0x20]; /* the fields of s_object_common_datum up to location */
	s_location location;
};
CHECK_OFFSET(s_object_location_view, location, 0x28);

/* Returns the selected campaign difficulty, or Easy outside the campaign. */
__forceinline short game_options_difficulty(s_current_game const *options)
{
	return options->game_mode == _game_mode_campaign_level ? options->difficulty : _game_difficulty_easy;
}

/* Advances effects and looping sounds by the frame's elapsed game time, after its ticks.
   Also reconfigures the graphics device if its settings have changed.
   At zero seconds only the effects receive a frame update. */
void __fastcall game_loop_frame_update(real seconds);

/* Runs up to tick_count ticks. A pending main loop request cuts the run short.
   In that case, subtracts skipped time from *elapsed_seconds down to zero, or clears it if no tick ran. */
void __fastcall game_loop_run_ticks(long tick_count, real *elapsed_seconds);

/* Applies one simulation update. A synchronous authority then sends the update to the clients, a distributed
   authority the controls of players and actors. Clients send nothing here. Only a running tick advances the
   world and clock. */
void __fastcall game_loop_tick(void);

/* True only for a cooperative campaign. */
bool __fastcall game_is_cooperative();

/* Returns true for synchronous and distributed play, on both clients and hosts. */
bool __fastcall game_simulation_uses_network();

/* Returns true on a client that receives entity changes from the host. */
bool __fastcall game_is_distributed_client();

/* Returns true if this machine decides event outcomes. Only a distributed client leaves them to the host. */
bool __fastcall game_decides_own_outcomes();

/* Returns true if the rules allow a dead player to return to a surviving teammate.
   A campaign on Legendary or with cooperative respawns disabled by a modifier returns false.
   In either case one death in co-op starts the revert countdown. Distributed clients leave it to the host.
   The result is true outside the campaign. */
bool __fastcall game_allows_cooperative_respawn();

/* Starts or cancels the five-second countdown to a checkpoint revert. Only a new start counts
   toward switching to the older checkpoint. Repeating the same request has no effect. */
void __fastcall game_revert_countdown_set(bool start);

/* Starts the seven-second countdown to the end of the match. Further calls leave the deadline alone. */
void __fastcall game_finish_countdown_start();

/* Returns true if the countdown to the end of the game has started and run out. */
bool __fastcall game_finish_countdown_done();

/* Keeps clusters visible from the given scenario camera point active. Pass a valid point index or NONE.
   NONE or a point outside all clusters clears the focus. */
void __fastcall game_focus_point_set(short point_index);

/* Returns true if this biped can start a ragdoll. The game allows up to three active ragdolls
   with at most eight players still present. More players rule out ragdolls altogether.
   Pass 0 for a biped hit in a lethal region whose ragdoll has not been delayed, or 1 otherwise.
   Only the first case can take the last slot. */
bool __fastcall game_can_start_ragdoll(long lacks_ragdoll_priority);

/* Wakes the level's script that d:\launch.txt names, if the file and the script exist. The name follows two
   whitespace-separated words, which are skipped, and runs up to a tab or line ending. */
void __fastcall game_launch_file_wake_script(void);

#endif
