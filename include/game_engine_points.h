#ifndef GAME_ENGINE_POINTS_H
#define GAME_ENGINE_POINTS_H

/* A player as game_engine_points.cpp reads it. The score lookup uses s_statborg_score_view in globals.h. */

#include "base_definitions.h"
#include "layout_checks.h"

/* a record of g_player_records */
struct s_game_engine_score_player
{
	byte unknown00[0xc0];
	char team_index; /* -1 without a team */
	byte unknownc1[0x21c - 0xc1];
};
CHECK_OFFSET(s_game_engine_score_player, team_index, 0xc0);
CHECK_SIZE(s_game_engine_score_player, 0x21c);

/* Returns the score of a player, or of the player's team in a team game. It is 0 outside a multiplayer
   match and for a player without a team in a team game. */
long __fastcall game_engine_get_player_score(dword player_index);

#endif
