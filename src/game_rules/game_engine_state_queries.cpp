// @flags /O2 /Gr
/* Questions about the state of the multiplayer match (g_multiplayer_match_state): whether a round is being
   played, whether the game has teams, and who leads alone. */

#include "base_definitions.h"
#include "globals.h"
#include "game_engine_standings.h"
#include "game_engine_shared_rules.h"
#include "game_variant_validation.h"
#include "game_loop.h"

// The round check is never inlined to match the original's code. game_engine_check_round_survivors
// (game_engine_shared_rules.cpp) has its own inline test.
__declspec(noinline) bool game_engine_is_round_active();

/* Tells whether a round is being played. It is over as soon as another state is requested, but on a distributed
   client only the current state counts. */
// @retail 0x15b2f0
bool game_engine_is_round_active()
{
	s_multiplayer_match_state *match = g_multiplayer_match_state;
	bool active = false;

	if (g_game_engine_table[match->engine_index] && match->round_state == _match_round_active &&
		(g_current_game->simulation_mode == _simulation_distributed_client || match->requested_round_state == _match_round_active))
		active = true;

	return active;
}

// @retail 0x15eaf0
bool game_engine_is_team_game()
{
	bool result = false;

	if (g_game_engine_table[g_multiplayer_match_state->engine_index])
		result = g_current_game->variant_flags.teams_enabled;

	return result;
}

// Reads the same team bit as game_engine_is_team_game.
// The volatile copy forces the compiler to store the team setting on the stack to match the original's code.
PRIVATE __forceinline byte standings_use_teams()
{
	byte result = 0;
	if (g_game_engine_table[g_multiplayer_match_state->engine_index])
	{
		result = g_current_game->rule_flags & k_variant_teams_flag;
		volatile byte observed_teams = result;
	}
	return result;
}

// Returns the team, or in a game without teams the player, that leads the current round alone. NONE if the
// first place is tied. The parameter is not used.
// @retail 0x15b330
long game_engine_get_sole_leader(bool unused_teams)
{
	s_standings standings;
	game_engine_build_standings(&standings, _rank_current_round, false);
	// Rank 0 means a sole leader. Rank 1 means a tie for first place.
	// As in the original, an empty list leaves the first rank unset.
	if (standings_use_teams())
	{
		if (standings.team_ranks[0] == 0)
			return standings.teams[0];
	}
	else if (standings.player_ranks[0] == 0)
		return standings.players[0];
	return NONE;
}
