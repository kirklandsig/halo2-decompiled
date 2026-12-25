/* Multiplayer scoring uses the victim's damage history to credit kills, assists and betrayals. */

#ifndef MULTIPLAYER_SCORE_TRACKING_H
#define MULTIPLAYER_SCORE_TRACKING_H

#include "base_definitions.h"

struct s_statborg;
struct s_statborg_columns;

/* AI and damage calculations use the selected difficulty during a campaign and Normal elsewhere. */
real __fastcall game_get_campaign_modifier(short row);

/* The statistic stays between -30000 and 30000. A counter of NONE skips the game results. Team variants
   can apply the same change to the player's team. */
void __fastcall game_engine_add_player_statistic(
	long player_index, long counter, s_statborg *statistics, long column, long delta, bool by_team);

/* Clearing one field marks the entire row for replication. */
void __fastcall game_engine_clear_player_statistic(long player_index, long column, s_statborg_columns *table);

/* A full reset also clears the streaks and last kill time outside the replicated part of the row. */
void __fastcall game_engine_reset_player_statistics(long player_index, s_statborg_columns *table);

/* Round scores carry into the totals and player streaks start over. During the finish countdown the last
   round's scores stay in the table. */
void __fastcall game_engine_accumulate_round_scores(s_statborg_columns *table);

/* Bits 0 through 15 select players and bits 16 through 23 select teams. On return the mask identifies only
   the rows that changed in the packet. */
void __stdcall game_engine_build_statistics_update(void *statistics_state, long mask_address, void *packet_data);

/* When a local player's betrayal or betrayal assist count rises, the game reports each incident
   separately, even if several arrive in one update. */
bool __stdcall game_engine_apply_statistics_update(void *statistics_state, long mask, void *packet_data);

/* The override callback takes precedence. Disabling callbacks still ends the pending stage. */
void __fastcall loading_progress_end();

/* The previous stage ends before its text changes. The new stage starts with up to 255 characters of
   status text and uses the override callback when one is set. */
void __stdcall loading_progress_begin(const char *text);

/* Swapping two players marks both rows for replication. A distributed client in mode 4 leaves the swap to
   the host. */
void __fastcall game_engine_swap_player_statistics(long first_slot, s_statborg_columns *table, long second_slot);

/* Friendly teams in the campaign use their alternate row at the selected difficulty. Without an alternate
   they use the original row at Normal difficulty. */
real __fastcall game_get_allegiance_modifier(short row, short team);

/* Team statistics use the same limits as player statistics. The optional results counter receives the
   team's new total after the limit is applied. */
void __fastcall game_engine_add_team_statistic(
	long team, s_statborg *statistics, long column, long counter, short volatile delta);

/* The center of the player's view holds one message. A betrayal prompt takes priority over a scripted
   message, which in turn takes priority over the active hint. */
void __fastcall player_hint_draw(long local_player_index);

#endif
