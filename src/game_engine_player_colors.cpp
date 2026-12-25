// @flags /O2 /Gr
/* The colors that a player's unit has in a multiplayer match. */

#include "base_definitions.h"
#include "globals.h"
#include "game_engine_shared_rules.h"
#include "player_team_colors.h"
#include "game_engine_player_colors.h"

// Fills all four colors even if the unit will not use them. Teams 0 through 7 supply the first color in
// team games. With team_index set to NONE, the first two colors are white.
// Returns true in multiplayer or when bit 3 of the appearance flags at byte 7 is set.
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
