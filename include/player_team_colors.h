/* Looks up team colors and applies team or default colors to a player's appearance. */

#ifndef PLAYER_TEAM_COLORS_H
#define PLAYER_TEAM_COLORS_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "real_math_types.h"

// The appearance has four palette indices. Random profiles use only the first
// sixteen colors, but the validator accepts two more.
enum
{
	k_appearance_color_count = 4,
	k_player_palette_count = 18,
	k_random_profile_color_count = 16,
	k_player_model_count = 4,
	k_player_emblem_foreground_count = 64,
	k_player_emblem_background_count = 32,
	k_invalid_emblem_flags = 0xf0
};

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

CHECK_SIZE(s_player_appearance, 0x10);
CHECK_OFFSET(s_player_appearance, model, 0x4);
CHECK_OFFSET(s_player_appearance, emblem_flags, 0x7);

/* how many bits a message uses for the foreground and the background of an emblem, and for its flags */
enum
{
	k_emblem_index_bits = 6,
	k_emblem_flag_bits = 4
};

color3f team_get_color(short team_index);
void player_get_appearance_colors(short team_index, bool use_default, s_player_appearance const *appearance, color3f *colors);

/* Tries the requested name first if nonempty, then random names until one is unique after truncation.
   Returns false after 100 collisions or if a random name is needed and the list is unavailable. */
bool __stdcall player_name_choose_unique(
	wchar_t *name, long length, const wchar_t *requested, long count, const wchar_t **names);

extern color3f const *g_color_rgb_pink;

#endif
