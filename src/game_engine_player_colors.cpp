// @flags /O2 /Gr
/* Chooses a player's four colors for units and for flags in Territories. */

#include "base_definitions.h"
#include "globals.h"
#include "game_engine_shared_rules.h"
#include "player_team_colors.h"
#include "game_engine_player_colors.h"

enum
{
	k_use_player_colors_flag = 8
};

// Always fill the palette. The return value tells the caller whether to apply it to the unit.
// An incoming team_index of NONE makes the first two colors white. With use_default false,
// a color_team of NONE keeps all four colors from the player's appearance.
// @retail 0x15f330
bool game_engine_get_player_colors(s_player_appearance const *appearance, short team_index, color3f *colors)
{
	long color_team = NONE;
	bool use_default = team_index == NONE;
	bool apply_colors = false;

	if (game_engine_get() || (appearance->emblem_flags & k_use_player_colors_flag))
	{
		if (game_engine_is_team_variant() && team_index >= 0 && team_index < k_variant_team_limit)
		{
			color_team = team_index;
		}
		apply_colors = true;
	}
	player_get_appearance_colors(color_team, use_default, appearance, colors);
	return apply_colors;
}
