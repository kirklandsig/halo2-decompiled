/* Groups teams into two sides for AI clumps and speech queues.
   A clump is a group of actors that share a list of targets. */

#ifndef AI_TEAM_SIDES_H
#define AI_TEAM_SIDES_H

/* The campaign teams have the numbers of their names in g_hs_team_names (hs_evaluation.cpp). */
enum
{
	k_ai_player_team = 1,
	k_ai_human_team = 2,
	k_ai_covenant_team = 3,
	k_ai_flood_team = 4,
	k_ai_sentinel_team = 5,
	k_ai_heretic_team = 6,
	k_ai_prophet_team = 7,
	_ai_side_player = 0,
	_ai_side_other = 1,
	k_ai_side_count = 2
};

/* Return _ai_side_player for k_ai_player_team, its campaign allies even while their alliance is broken
   (repeated incidents have made the teams hostile, see game_allegiances.h), and
   teams that do not oppose it in multiplayer. Return _ai_side_other for NONE and all other teams. */
long __declspec(noinline) ai_team_get_side(short team);

#endif
