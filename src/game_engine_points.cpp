// @flags /O2 /Gr
/* Looks up the score that counts for a player in a multiplayer match. */

#include "base_definitions.h"
#include "globals.h"
#include "game_engine_interface.h"
#include "game_engine_points.h"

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
		s_game_engine_score_player *player = (s_game_engine_score_player *)(g_player_records->data + (player_index & 0xffff) * sizeof(s_game_engine_score_player));
		bool uses_teams = false;
		if (engine)
		{
			uses_teams = TEST_FIELD_BIT(g_current_game->variant_flags.bit0);
		}
		if (uses_teams)
		{
			char team_index = player->team_index;
			if (team_index != -1)
			{
				score = scores->teams[team_index].round_score;
			}
		}
		else
		{
			score = scores->players[player_index & 0xffff].round_score;
		}
	}

	return score;
}
