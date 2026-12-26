// @flags /O2 /Gr
/* Groups teams by their relation to the player team (team 1) for AI groups and speech queues. */

#include "base_definitions.h"
#include "globals.h"
#include "game_loop.h"
#include "ai_team_sides.h"
#include "game_allegiances.h"
#include "bit_vector.h"
#include "biped_airborne.h"

// Returns _ai_side_player for the player's team and its allies, and _ai_side_other otherwise.
// Campaign uses the alliance even during a dispute. Multiplayer asks the current game engine
// whether the team opposes the player's team.
__declspec(noinline)
// @retail 0x20f040
long ai_team_get_side(short team)
{
	if (team != k_ai_player_team)
	{
		if (team == NONE)
			return _ai_side_other;

		long game_type = g_current_game->game_type;
		bool ally;

		if (game_type == _game_state_campaign)
		{
			if (team < 0 || team >= k_allegiance_team_count)
				return _ai_side_other;
			ally = bit_vector_has_bit(g_game_allegiance_globals->ally_bits,
				team * k_allegiance_team_count + k_ai_player_team);
		}
		else if (game_type == _game_state_multiplayer)
		{
			ally = !game_engine_is_opposing_team(team, k_ai_player_team);
		}
		else
		{
			return _ai_side_other;
		}

		if (!ally)
			return _ai_side_other;
	}

	return _ai_side_player;
}
