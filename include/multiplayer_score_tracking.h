/* Round scores and player and team statistics travel from the host to each machine. */

#ifndef MULTIPLAYER_SCORE_TRACKING_H
#define MULTIPLAYER_SCORE_TRACKING_H

#include "base_definitions.h"

struct s_statborg;
struct s_statborg_columns;

/* Add delta as a signed short and limit the statistic to -30000 through 30000. A counter of NONE
   skips the game results. With by_team set in a team variant, also add delta to the player's team
   if the player has one. */
void __fastcall game_engine_add_player_statistic(
	long player_index, long counter, s_statborg *statistics, long column, long delta, bool by_team);

/* Team statistics use the same limits as player statistics. The optional results counter receives the
   team's new total after the limit is applied. */
void __fastcall game_engine_add_team_statistic(
	long team, s_statborg *statistics, long column, long counter, short volatile delta);

/* Clearing one field marks the entire row for replication. */
void __fastcall game_engine_clear_player_statistic(long player_index, long column, s_statborg_columns *table);

/* A full reset also clears the streaks and last kill time outside the replicated part of the row. */
void __fastcall game_engine_reset_player_statistics(long player_index, s_statborg_columns *table);

/* Swapping two players marks both rows for replication. Distributed clients leave the swap to the host. */
void __fastcall game_engine_swap_player_statistics(long first_slot, s_statborg_columns *table, long second_slot);

/* Round scores carry into the totals and player streaks start over. During the finish countdown the last
   round's scores stay in the table. */
void __fastcall game_engine_accumulate_round_scores(s_statborg *table);

/* mask_address points to a dword. Bits 0 through 15 select players and bits 16 through 23 select teams.
   Compare the first nine columns of each selected row with the previous s_score_update_packet in packet_data.
   Update the packet and leave only the changed rows in the mask. */
void __stdcall game_engine_build_statistics_update(void *statistics_state, long mask_address, void *packet_data);

/* Apply the selected rows and return true. When a local player's betrayal or betrayal assist count rises,
   the game reports each incident separately, even if several arrive in one update. */
bool __stdcall game_engine_apply_statistics_update(void *statistics_state, long mask, void *packet_data);

#endif
