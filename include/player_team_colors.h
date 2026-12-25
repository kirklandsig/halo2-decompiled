/* Looks up team colors and applies team or default colors to a player's appearance. */

#ifndef PLAYER_TEAM_COLORS_H
#define PLAYER_TEAM_COLORS_H

#include "base_definitions.h"
#include <stddef.h>
#include "real_math_types.h"

/* the appearance of a player (at +0x84 of a player record). colors are four indices for
   player_color_from_index */
enum { k_appearance_color_count = 4 };

struct s_player_appearance
{
	char colors[k_appearance_color_count];
	union
	{
		byte model_and_emblem[0x10 - 0x04];
		struct
		{
			char model;
			byte emblem_foreground;
			byte emblem_background;
			byte emblem_flags;
		};
	};
};

color3f team_get_color(short team_index);
void player_get_appearance_colors(short team_index, bool use_default, s_player_appearance const *appearance, color3f *colors);

/* Tries the requested name first if nonempty, then random names until one is unique after truncation.
   Returns false after 100 collisions or if a random name is needed and the list is unavailable. */
bool __stdcall player_name_choose_unique(
	wchar_t *name, long length, const wchar_t *requested, long count, const wchar_t **names);

extern color3f const *g_color_rgb_pink;

#endif
