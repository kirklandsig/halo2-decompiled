/* Whether a dead player may respawn: the player needs a life left, a place under the living player limit
   and, with team balancing on, a place on the team. */

#ifndef GAME_ENGINE_RESPAWN_RULES_H
#define GAME_ENGINE_RESPAWN_RULES_H

/* Returns whether a player is dead with no lives left, in a game with limited lives. */
bool __fastcall player_is_out_of_lives(long player_index);

/* Returns true if a dead player must wait for a place under the living player limit.
   Living players count first, then players with lives left in order of death, lower slot first on ties.
   In team games only teammates compete for places. The player's own lives are checked separately. */
bool __fastcall player_respawn_is_queued(long player_index);

/* Returns true if a dead player must wait to keep the teams even when team balancing is on.
   In a team game the player must be on a team, because the team selects a counter.
   Each occupied team counts living players and those with lives left who pass the queue test.
   The lowest count sets the limit, with a minimum of two. On a larger team, living players take
   priority, then teammates with lives left in death order, including those still queued. */
bool __fastcall player_respawn_is_balance_limited(long player_index);

#endif
