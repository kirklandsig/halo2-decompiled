/* The round score that counts for a player in the current game type. */

#ifndef GAME_ENGINE_POINTS_H
#define GAME_ENGINE_POINTS_H

#include "base_definitions.h"

/* Returns the team score in team games and the individual score otherwise.
   Returns zero outside multiplayer or for a player without a team in a team game. */
long __fastcall game_engine_get_player_score(dword player_index);

#endif
