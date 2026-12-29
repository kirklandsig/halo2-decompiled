/* Changes to the match's table of scores and statistics (s_statborg), which has a row for each player and team.
   The host replicates it through a simulation entity, whose state holds a copy of the scores (s_replicated_scores
   in multiplayer_score_tracking.cpp). Build below puts the changed rows into that copy, and apply takes them out on
   the other machines.
   In the functions here, column is a column of the table and counter a statistic of the game results. */

#ifndef MULTIPLAYER_SCORE_TRACKING_H
#define MULTIPLAYER_SCORE_TRACKING_H

#include "base_definitions.h"

struct s_statborg;
struct s_statborg_columns;

/* Adds delta, as a signed short, to a player's statistic and limits it to -30000 through 30000. A counter of
   NONE skips the game results. With by_team set in a team variant, also adds delta to the player's team
   if the player has one. */
void __fastcall game_engine_add_player_statistic(
	long player_index, long counter, s_statborg *statistics, long column, long delta, bool by_team);

/* Adds delta to a team's statistic, within the same limits as for a player. Unless counter is NONE, the game
   results get the new total too, while they are enabled and not locked, and apply their own limits to it. */
void __fastcall game_engine_add_team_statistic(
	long team, s_statborg *statistics, long column, long counter, short volatile delta);

/* Sets one of a player's statistics to zero and marks the entire row for replication. */
void __fastcall game_engine_clear_player_statistic(long player_index, long column, s_statborg_columns *table);

/* Clears a player's entire row, also the streaks and last kill time outside the replicated part. */
void __fastcall game_engine_reset_player_statistics(long player_index, s_statborg_columns *table);

/* Exchanges the rows of two players and marks both for replication. Distributed clients, whose state comes from
   the host, leave the swap to it. */
void __fastcall game_engine_swap_player_statistics(long first_slot, s_statborg_columns *table, long second_slot);

/* Adds the round scores to the totals and starts the player streaks over. During the finish countdown the last
   round's scores stay in the table. */
void __fastcall game_engine_accumulate_round_scores(s_statborg *table);

/* Brings the s_replicated_scores at entity_state up to date with the first nine columns of the selected rows of the
   table. mask_address points to a dword. Bits 0 through 15 select players and bits 16 through 23 select teams.
   Only the rows that differed from the entity's copy stay in the mask. */
void __stdcall game_engine_build_statistics_update(void *score_table, long mask_address, void *entity_state);

/* Copies the selected rows from the scores at entity_state into the table and returns true. When a
   local player's betrayal or betrayal assist count rises, the game reports each incident separately, even if
   several arrive in one update. */
bool __stdcall game_engine_apply_statistics_update(void *score_table, long mask, void *entity_state);

#endif
