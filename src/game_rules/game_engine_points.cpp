// @flags /O2 /Gr
/* Looks up the current round score used to announce how many points a player or team needs to win. */

#include "base_definitions.h"
#include "globals.h"
#include "game_engine_interface.h"
#include "game_engine_points.h"
#include "player_datum.h"

/* Returns the score of a player, or of the player's team in a team game. It is 0 outside a multiplayer match
   and for a player without a team in a team game. */
// @retail 0x19fc70
long game_engine_get_player_score(dword player_index)
{
	c_game_engine_interface *engine = g_game_engine_table[g_multiplayer_match_state->engine_index];
	s_statborg_score_view *scores = 0;
	if (engine)
	{
		scores = &g_multiplayer_match_state->score_view;
	}
	long score = 0;

	if (scores)
	{
		s_player_datum *player = PLAYER_DATUM_AT(player_index);
		bool uses_teams = false;

		// The engine is tested twice to match the original's code. Bit 0 of variant_flags selects team scoring.
		if (engine)
		{
			uses_teams = TEST_FIELD_BIT(g_current_game->variant_flags.teams_enabled);
		}
		if (uses_teams)
		{
			char team_index = player->team;
			if (team_index != NONE)
			{
				score = scores->teams[team_index].round_score;
			}
		}
		else
		{
			score = scores->players[player_index & k_player_slot_mask].round_score;
		}
	}

	return score;
}
