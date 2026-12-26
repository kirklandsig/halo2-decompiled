/* A dead player may be out of lives or have to wait for a place under the living player limit. */

#ifndef GAME_ENGINE_RESPAWN_RULES_H
#define GAME_ENGINE_RESPAWN_RULES_H

/* Returns whether a player is dead with no lives left, in a game with limited lives. */
bool __fastcall player_is_out_of_lives(long player_index);

/* Returns true if a dead player must wait for a place under the living player limit.
   Living players count first, then players with lives left in order of death, lower slot first on ties.
   In team games only teammates compete for places. */
bool __fastcall player_respawn_is_queued(long player_index);

/* With team balancing on, returns true if the player must wait to keep the teams even.
   The smallest occupied team's count of living and eligible players sets the limit, with a minimum of two. */
bool __fastcall player_respawn_is_balance_limited(long player_index);

#endif
