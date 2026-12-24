// @flags /O2 /Ob1 /Gr
/* GAME_ENGINE_STATISTICS_ACCESS.CPP: game engine queries outside lane Q's region that its
   game engine code calls (the team test and the statistics getter) */

#include "base_definitions.h"
#include "globals.h"
#include "game_engine_shared_rules.h"

// @retail 0x161e60
bool game_engine_team_is_active(long team)
{
	bool result = false;

	if (game_engine_is_team_variant() && team >= 0 && team < 8)
	{
		result = (game_engine_multiplayer_state()->team_mask & (1 << team)) != 0;
	}
	return result;
}

// @retail 0x162030
s_statborg *game_engine_get_statborg()
{
	return game_engine_statborg_inline();
}
