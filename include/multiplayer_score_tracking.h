/* Round scores and player and team statistics travel from the host to each machine.
   Campaign difficulty, loading progress and the hint at the center of the screen also have helpers here. */

#ifndef MULTIPLAYER_SCORE_TRACKING_H
#define MULTIPLAYER_SCORE_TRACKING_H

#include "base_definitions.h"

struct s_statborg;
struct s_statborg_columns;

/* AI and damage calculations use the selected difficulty during a campaign and Normal elsewhere. */
real __fastcall game_get_campaign_modifier(short row);

/* For a campaign team that is not an enemy of the player, rows 0 through 3 use rows 4 through 7
   at the selected difficulty. Rows 4 through 34 use the original row at Normal difficulty.
   Enemy teams use the campaign modifier. Outside the campaign all teams use Normal. */
real __fastcall game_get_allegiance_modifier(short row, short team);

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
void __fastcall game_engine_accumulate_round_scores(s_statborg_columns *table);

/* mask_address points to a dword. Bits 0 through 15 select players and bits 16 through 23 select teams.
   Compare the first nine columns of each selected row with the previous s_score_update_packet in packet_data.
   Update the packet and leave only the changed rows in the mask. */
void __stdcall game_engine_build_statistics_update(void *statistics_state, long mask_address, void *packet_data);

/* Apply the selected rows and return true. When a local player's betrayal or betrayal assist count rises,
   the game reports each incident separately, even if several arrive in one update. */
bool __stdcall game_engine_apply_statistics_update(void *statistics_state, long mask, void *packet_data);

/* The previous stage ends before its text changes. The new stage starts with up to 255 characters of
   status text and uses the override callback when one is set. */
void __stdcall loading_progress_begin(const char *text);

/* The override callback takes precedence. Disabling callbacks still ends the pending stage. */
void __fastcall loading_progress_end();

/* Disabled hints suppress all three messages. A betrayal prompt takes priority over a scripted
   message, which in turn takes priority over the active hint. */
void __fastcall player_hint_draw(long local_player_index);

#endif
