/* Records multiplayer players, teams, machines and statistics. In a distributed game
   the host sends each client the changes, up to and including the final results. Leaving the map closes
   unfinished results after simulation shutdown. The event recorder uses player_get_body_position
   to locate a player's current or previous unit. */

#ifndef GAME_RESULTS_RECORD_AND_UPDATES_H
#define GAME_RESULTS_RECORD_AND_UPDATES_H

#include "base_definitions.h"

struct s_game_results_snapshot;
struct s_game_results_update;
struct s_results_machines_view;
union point3f;

/* Adds delta to the player and team counters, clamping each to the statistic's range. Both counter operations
   take a player slot from 0 through 15, without the high bits of the player index, and skip a player or team
   of NONE. They do nothing while recording is disabled or locked.
   statistic_index is a row from 0 through 44 of g_game_results_statistic_table (game_results_snapshot.h).
   e_game_statistic (game_results_queries.h) names many of these rows. */
void __fastcall game_results_add_statistic(long player_slot, long team_index, long statistic_index, long delta);

/* Sets the selected counters to value clamped to the statistic's range. */
void __fastcall game_results_set_statistic(long player_slot, long team_index, long statistic_index, long value);

/* Compares the current snapshot with the previous one and builds the update that the host sends. Includes the
   start time whenever present and the end time when final, even if unchanged. */
void __stdcall game_results_build_update(
	s_game_results_snapshot const *previous, s_game_results_snapshot const *current, s_game_results_update *update);

/* Lists active player and team slots by standing, breaking ties by higher score. Allow 16 indices
   in each array. Both counts are zero unless the results are valid and final. */
void __fastcall game_results_list_players_and_teams(
	long *player_indices, long *player_count, long *team_count, long *team_indices);

/* Returns the first used slot with this hardware address or NONE. Both machine lookups take the
   results block beginning at g_game_results.valid, after the recorder state. */
long __fastcall game_results_find_machine(s_results_machines_view *results, byte const *address);

/* Returns a final counter or NONE if results are invalid, unfinished or neither index is given.
   Pass a player slot from 0 through 15 without the high bits. Use NONE to omit either index.
   The team takes precedence. statistic_index is the same as for game_results_add_statistic. */
long __fastcall game_results_get_statistic(long player_slot, long team_index, long statistic_index);

/* Finds the machine in the results that is marked as the host of the game, or -1. */
long __fastcall game_results_find_host_machine(byte *results_from_valid);

/* Refreshes teams, players and machine connections each running tick while recording is enabled
   and the results are still open. A score change also refreshes standings. */
void __fastcall game_results_update(void);

/* Marks results final. Builds postgame rows if an engine is active.
   In multiplayer, tries to report this game's registered online round.
   Otherwise it marks any online round in progress to end early if the game is multiplayer.
   Only the host tries to queue complete multiplayer results for upload. */
void __fastcall game_results_finish(void);

/* Stops recording when the game leaves the map. Marks unfinished results incomplete before
   closing them. Does nothing without a multiplayer engine. */
void __fastcall game_results_finish_incomplete(void);

/* Copies the host's snapshot into the local results and closes them if the snapshot is final.
   Ignores the snapshot if the local results are already final. */
void __fastcall game_results_load_snapshot(s_game_results_snapshot *record);

/* Stores the end time. If there is no host, the local machine becomes host if it is in the results. */
void __fastcall game_results_set_end_time(void);

/* Moves records and statistics to current roster slots by player ID while recording open results.
   New players get zero counters and standing NONE but keep the slot's score. Vacant slots keep records but lose counters.
   Departed players can still match. Events use the new slots or NONE for unmatched players. */
void __fastcall game_results_rearrange_players(void);

/* Returns true if it writes the world position of the player's current or previous unit.
   Uses the previous unit only if the current one is gone. Returns false if neither exists.
   This lookup also accepts a full player index. */
bool __fastcall player_get_body_position(long player_index, point3f *position);

/* Adds participating teams while recording open results. Teams stay after their players leave. */
void __fastcall game_results_mark_active_teams(void);

/* Clears the results. With a multiplayer engine, copies the rules, roster and machines
   from the options, looks up any named playlist (hopper) and starts recording
   on every machine except distributed clients. */
void __fastcall game_results_start(void);

#endif
