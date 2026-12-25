/* A dead player may be out of lives or have to wait for a place under the living player limit. */

#ifndef GAME_ENGINE_RESPAWN_RULES_H
#define GAME_ENGINE_RESPAWN_RULES_H

/* Returns whether a player is dead with no lives left, in a game with limited lives. */
bool __fastcall player_is_out_of_lives(long player_index);

/* Living players take places under living_player_limit first. */
bool __fastcall player_respawn_is_queued(long player_index);

/* With team balancing on, count living players and those able to respawn under living_player_limit. */
bool __fastcall player_respawn_is_balance_limited(long player_index);

#endif
