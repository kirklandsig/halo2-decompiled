/* The results of a multiplayer game: starting them, keeping them up to date and closing them, and the
   updates in which the host sends the changes to the other machines. */

#ifndef GAME_RESULTS_RECORD_AND_UPDATES_H
#define GAME_RESULTS_RECORD_AND_UPDATES_H

#include "base_definitions.h"

struct s_game_results_snapshot;
struct s_game_results_update;
struct s_address_table;
union point3f;

/* Adds to a statistic for a player, a team or both, held within the limits of that statistic. -1
   leaves the player or the team out. */
void __fastcall game_results_add_statistic(long player_index, long team_index, long statistic_index, long delta);

/* Sets a statistic for a player, a team or both, held within the limits of that statistic. -1 leaves
   the player or the team out. */
void __fastcall game_results_set_statistic(long player_index, long team_index, long statistic_index, long value);

/* Includes the start time whenever present and the end time when final, even if unchanged. */
void __stdcall game_results_build_update(
	s_game_results_snapshot const *previous, s_game_results_snapshot const *current, s_game_results_update *update);

/* Lists the players and the teams that took part, each best first. Both lists are empty until the results
   are final. */
void __fastcall game_results_list_players_and_teams(
	long *player_indices, long *player_count, long *team_count, long *team_indices);

/* Finds the place of a machine in the results by its address, or -1. */
long __fastcall game_results_find_machine(s_address_table *table, byte const *address);

/* Gets a player or team statistic once the results are final, or -1. */
long __fastcall game_results_get_statistic(long player_index, long team_index, long statistic_index);

/* Finds the machine in the results that is marked as the host of the game, or -1. */
long __fastcall game_results_find_host_machine(byte *results);

/* Updates teams, player settings and machines each tick. */
void __fastcall game_results_update(void);

/* Closes the results at the end of a game. */
void __fastcall game_results_finish(void);

/* Stops recording when the map is left. Results that are not final yet are marked as incomplete and
   closed. */
void __fastcall game_results_finish_incomplete(void);

/* Takes over a record received from the host as the results of this machine, and closes them once the
   host's are final. Final results are not changed any more. */
void __fastcall game_results_load_snapshot(s_game_results_snapshot *record);

/* Stores the end time. If there is no host, the local machine becomes host if it is in the results. */
void __fastcall game_results_set_end_time(void);

/* When players change, matches them by identifier and moves their records and statistics to the new
   indices. */
void __fastcall game_results_rearrange_players(void);

bool __fastcall player_get_body_position(long player_index, point3f *position);
void __fastcall game_results_mark_active_teams(void);

/* Starts the results when a map begins: clears them and, in a multiplayer game, fills in the hopper, the
   rules, the players, the teams and the machines from the options of the game. */
void __fastcall game_results_start(void);

#endif
