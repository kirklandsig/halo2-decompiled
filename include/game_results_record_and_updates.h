/* The game records players, teams, machines and statistics. In a distributed game the host
   sends changes to the clients until the game ends or the map is left.
   The event recorder uses player_get_body_position to locate a player's current or previous unit. */

#ifndef GAME_RESULTS_RECORD_AND_UPDATES_H
#define GAME_RESULTS_RECORD_AND_UPDATES_H

#include "base_definitions.h"

struct s_game_results_snapshot;
struct s_game_results_update;
struct s_address_table;
union point3f;

/* Adds delta to the player and team counters, clamping each to the statistic's range. Both counter operations
   take a player slot from 0 through 15, without the high bits of the player index, and skip a player or team
   of NONE. They do nothing while recording is disabled or locked. */
void __fastcall game_results_add_statistic(long player_index, long team_index, long statistic_index, long delta);

/* Sets the selected counters to value clamped to the statistic's range. */
void __fastcall game_results_set_statistic(long player_index, long team_index, long statistic_index, long value);

/* Compares the current snapshot with the previous one and builds the update that the host sends. Includes the
   start time whenever present and the end time when final, even if unchanged. */
void __stdcall game_results_build_update(
	s_game_results_snapshot const *previous, s_game_results_snapshot const *current, s_game_results_update *update);

/* Lists active player and team slots by standing, breaking ties by higher score. Allow 16 indices
   in each array. Both counts are zero unless the results are valid and final. */
void __fastcall game_results_list_players_and_teams(
	long *player_indices, long *player_count, long *team_count, long *team_indices);

/* Returns the first used slot with this hardware address or NONE. Both machine lookups take the
   results block beginning at valid, after the recorder state. */
long __fastcall game_results_find_machine(s_address_table *table, byte const *address);

/* Returns the final counter or NONE. Pass a player slot from 0 through 15 without the
   high bits of the player index. Pass NONE for the team to read the player counter.
   If both indices are supplied, the team takes precedence. */
long __fastcall game_results_get_statistic(long player_index, long team_index, long statistic_index);

/* Finds the machine in the results that is marked as the host of the game, or -1. */
long __fastcall game_results_find_host_machine(byte *results_from_valid);

/* Refreshes teams, players and machine connections each tick while recording is enabled and
   the results are still open. A score change also refreshes standings. */
void __fastcall game_results_update(void);

/* Marks results final and builds the postgame rows. Reports registered online rounds.
   Only the host tries to queue the results of a complete multiplayer game for upload. */
void __fastcall game_results_finish(void);

/* Stops recording when the game leaves the map. Marks unfinished results incomplete before
   closing them. Does nothing without a multiplayer engine. */
void __fastcall game_results_finish_incomplete(void);

/* Takes over a record received from the host as the results of this machine, and closes them once the
   host's are final. Final results are not changed any more. */
void __fastcall game_results_load_snapshot(s_game_results_snapshot *record);

/* Stores the end time. If there is no host, the local machine becomes host if it is in the results. */
void __fastcall game_results_set_end_time(void);

/* Moves player records and statistics to the current roster slots by matching identifiers.
   Runs only while recording is enabled and the results are still open. New players start
   with empty statistics. Vacant slots keep their player records but lose their statistics.
   Recorded events follow the new slots and use NONE for departed players. */
void __fastcall game_results_rearrange_players(void);

/* Returns true if it writes the world position of the player's current or previous unit.
   Uses the previous unit only if the current one is gone. Returns false if neither exists.
   This lookup also accepts a full player index. */
bool __fastcall player_get_body_position(long player_index, point3f *position);

/* Adds teams as they take part. A team stays in the results after its last player leaves. */
void __fastcall game_results_mark_active_teams(void);

/* Clears the results block. With a multiplayer engine, copies the rules, roster and machines from
   the game options and looks up the matchmaking playlist settings (the hopper).
   Starts recording on every machine except distributed clients. */
void __fastcall game_results_start(void);

#endif
