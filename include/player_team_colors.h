/* Looks up team colors and applies team or default colors to a player's appearance. */

#ifndef PLAYER_TEAM_COLORS_H
#define PLAYER_TEAM_COLORS_H

#include "base_definitions.h"
#include "real_math_types.h"

/* the appearance of a player (at +0x84 of a player record). colors are four indices for
   player_color_from_index */
struct s_player_appearance
{
	char colors[4];
	byte model_and_emblem[0x10 - 0x04];
};

color3f team_get_color(short team_index);
void player_get_appearance_colors(short team_index, bool use_default, s_player_appearance const *appearance, color3f *colors);

#endif
