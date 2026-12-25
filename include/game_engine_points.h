#ifndef GAME_ENGINE_POINTS_H
#define GAME_ENGINE_POINTS_H

/* A player as game_engine_points.cpp reads it. The scores are s_game_engine_scores in globals.h. */

#include "base_definitions.h"
#include <stddef.h>

/* a record of g_player_records */
struct s_game_engine_score_player
{
	byte unknown00[0xc0];
	char team_index; /* -1 without a team */
	byte unknownc1[0x21c - 0xc1];
};
typedef char assert_game_engine_score_player_team[(offsetof(s_game_engine_score_player, team_index) == 0xc0) ? 1 : -1];
typedef char assert_game_engine_score_player_size[(sizeof(s_game_engine_score_player) == 0x21c) ? 1 : -1];

/* Returns the score of a player, or of the player's team in a team game. It is 0 outside a multiplayer
   match and for a player without a team in a team game. */
long __fastcall game_engine_get_player_score(dword player_index);

#endif
