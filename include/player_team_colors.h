/* The colors, model and emblem in a player's profile, the colors shown in a team game
   and the choice of a name that no other player is using. */

#ifndef PLAYER_TEAM_COLORS_H
#define PLAYER_TEAM_COLORS_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "player_datum.h"
#include "real_math_types.h"

/* Random profiles use the first sixteen colors. The game accepts two more. */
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

/* Messages use six bits for either emblem index, even though only 32 backgrounds are valid. */
enum
{
	k_emblem_index_bits = 6,
	k_emblem_flag_bits = 4
};

/* Profiles and session players keep the four colors here as palette indices. A color or the model may be NONE.
   emblem_flags has four valid bits. Bits 0 to 2 give the emblem functions their values
   (player_appearance_get_function_value in player_lifecycle.cpp). Bit 3 applies the player's colors to a unit
   outside multiplayer (game_engine_get_player_colors). */
struct s_player_appearance
{
	char colors[k_appearance_color_count];
	union
	{
		byte model_and_emblem[s_player_datum::k_appearance_size - k_appearance_color_count];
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

/* Shows that a color is missing, such as a team's (team_get_color). */
extern color3f const *g_color_rgb_pink;

/* Returns the color of a team, or pink if the multiplayer globals tag or the team's entry is missing. */
color3f team_get_color(short team);

/* Writes all four player colors, using white for missing palette entries. With use_default the first
   two are white. Otherwise, if team_index is not NONE, the team color goes first and the player's
   first color goes second. The last two always come from the player's appearance. */
void player_get_appearance_colors(
	short team_index, bool use_default, s_player_appearance const *appearance, color3f *colors);

/* Writes a name that differs from each of the count names to name and returns true.
   Tries a nonempty requested name first, then random names. Compares each truncated candidate
   with the supplied names, including case.
   capacity must be positive and counts wide characters including the terminator. The function clears name
   before it reads requested, so the two need separate buffers.
   Returns false after 100 collisions or if a random name is needed and the list is unavailable.
   On failure, name holds the last candidate or an empty string if none was tried. */
bool __stdcall player_name_choose_unique(
	wchar_t *name, long capacity, const wchar_t *requested, long count, const wchar_t **names);

#endif
