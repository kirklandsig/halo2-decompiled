#ifndef GAME_ENGINE_POINTS_H
#define GAME_ENGINE_POINTS_H

#include "base_definitions.h"

/* Returns the score of a player, or of the player's team in a team game. It is 0 outside a multiplayer
   match and for a player without a team in a team game. */
long __fastcall game_engine_get_player_score(dword player_index);

#endif
