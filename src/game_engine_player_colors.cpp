// @flags /O2 /Gr
/* The colors that a player's unit has in a multiplayer match. */

#include "base_definitions.h"
#include "globals.h"
#include "game_engine_shared_rules.h"
#include "player_team_colors.h"

// Gets the four colors of a player from the appearance and, in a team game, the team; a player without a team
// (NONE) gets white for the first two. Returns whether the unit should use them: always in a multiplayer
// match, otherwise only if bit 3 of the appearance's last emblem byte (byte 7) is set.
// @retail 0x15f330
bool game_engine_get_player_colors(s_player_appearance const *appearance, short team_index, color3f *colors)
{
	long color_team = NONE;
	bool use_default = team_index == NONE;
	bool result = false;

	if (game_engine_get() || (((byte const *)appearance)[7] & 8))
	{
		if (game_engine_is_team_variant() && team_index >= 0 && team_index < 8)
		{
			color_team = team_index;
		}
		result = true;
	}
	player_get_appearance_colors(color_team, use_default, appearance, colors);
	return result;
}
