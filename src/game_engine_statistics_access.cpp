// @flags /O2 /Ob1 /Gr
/* Two questions about the multiplayer match: whether a team takes part, and where the scores are. They have a
   file of their own to match the original's code. */

#include "base_definitions.h"
#include "globals.h"
#include "game_engine_shared_rules.h"
#include "game_engine_statistics_access.h"

// Tells whether a team has had a player in this match, even if all its players have left.
// Returns false in a game without teams.
// @retail 0x161e60
bool game_engine_team_has_participated(long team)
{
	bool result = false;

	if (game_engine_is_team_variant() && team >= 0 && team < k_variant_team_limit)
	{
		result = (game_engine_multiplayer_state()->participating_teams & (1 << team)) != 0;
	}
	return result;
}

// Returns the scores of the players and teams, or null without a multiplayer engine.
// @retail 0x162030
s_statborg *game_engine_get_statborg()
{
	return game_engine_statborg_inline();
}
