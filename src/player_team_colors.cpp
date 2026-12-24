// @flags /O2 /Gr
/* The colors of a player, from their appearance and team, and the names that players get when their own name
   is empty or taken. The team colors and the random names come from the multiplayer globals tag. */

#include "base_definitions.h"
#include "globals.h"
#include "real_math_types.h"
#include "player_team_colors.h"

color3f player_color_from_index(long index);

/* Pink is the fallback when the multiplayer tag index is NONE or the team index is out of range. */
color3f const *g_color_rgb_pink = (color3f const *)&g_color_opaque_pink.red;

/* the part of the multiplayer globals that all game types share; +4 of name_string_references is the text tag
   with the random player names */
struct s_team_colors
{
	byte name_string_references[0x10];
	long team_color_count;
	color3f *team_colors;
};

/* the multiplayer globals tag (index at +0x16c of the globals) */
struct s_multiplayer_globals
{
	long universal_count;
	s_team_colors *universal;
};

// @retail 0x7f720
color3f team_get_color(short team)
{
	short team_index = (short)team;
	long tag_index = g_globals_tag->index;
	color3f result = *g_color_rgb_pink;

	if (tag_index != NONE)
	{
		s_team_colors *universal = ((s_multiplayer_globals *)g_tag_instances[tag_index & 0xffff].bytes)->universal;

		if (team_index >= 0 && team_index < universal->team_color_count)
		{
			result = universal->team_colors[team_index];
		}
	}

	return result;
}

// Gets the four colors of an appearance. On a team (team_index is not NONE) the first becomes the team color
// and the second the first color of the appearance. With use_default these two are white instead.
// @retail 0x7f790
void player_get_appearance_colors(short team_index, bool use_default, s_player_appearance const *appearance, color3f *colors)
{
	colors[0] = player_color_from_index(appearance->colors[0]);
	colors[1] = player_color_from_index(appearance->colors[1]);
	colors[2] = player_color_from_index(appearance->colors[2]);
	colors[3] = player_color_from_index(appearance->colors[3]);

	if (use_default)
	{
		colors[0] = *(color3f const *)g_color_rgb_white;
		colors[1] = *(color3f const *)g_color_rgb_white;
	}
	else
	{
		long team = *(volatile long *)&team_index;
		if ((short)team != NONE)
		{
			colors[0] = team_get_color(team);
			colors[1] = player_color_from_index(appearance->colors[0]);
		}
	}
}

#include <wchar.h>
#include "main_messages.h"
long string_get_text_handle(long index);

// Looks up a random player name using the string id of a number from 0 to 99. Capacity is in characters.
// Returns false if the name list is unavailable. An empty result from the lookup still counts as success.
// @retail 0x7f5b0
bool player_name_choose_random(word *name, long capacity)
{
	bool result = false;
	word text[256];
	if (g_globals_tag && g_globals_tag->index != NONE)
	{
		s_multiplayer_globals *settings =
			(s_multiplayer_globals *)g_tag_instances[g_globals_tag->index & 0xffff].bytes;
		if (settings->universal_count > 0)
		{
			s_team_colors *universal = settings->universal;
			if (*(long *)(universal->name_string_references + 4) != NONE)
			{
				g_random_seeds->seed = 1664525 * g_random_seeds->seed + 1013904223;
				short index = (short)(((g_random_seeds->seed >> 16) * 100) >> 16);
				text[0] = 0;
				localized_text_copy(*(long *)(universal->name_string_references + 4), string_get_text_handle(index), text);
				wcsncpy((wchar_t *)name, (const wchar_t *)text, capacity - 1);
				name[capacity - 1] = 0;
				result = true;
			}
		}
	}
	return result;
}

// Tries the requested name first if nonempty, then random names until one is unique after truncation.
// Returns false after 100 collisions or if a random name is needed and the list is unavailable.
// @retail 0x7f660
bool __stdcall player_name_choose_unique(wchar_t *name, long length, const wchar_t *requested, long count, const wchar_t **names)
{
	long attempt = 0;
	bool result = false;
	wcsncpy(name, L"", length - 1);
	name[length - 1] = 0;
	for (; attempt < 100; attempt++)
	{
		if (attempt == 0 && requested && wcslen(requested) > 0)
		{
			wcsncpy(name, requested, length - 1);
			name[length - 1] = 0;
		}
		else if (!player_name_choose_random((word *)name, length))
			break;
		result = true;
		for (long i = 0; i < count; i++)
		{
			const wchar_t *other = names[i];
			if (!wcscmp(other, name))
			{
				result = false;
				break;
			}
		}
		if (result)
			break;
	}
	return result;
}
