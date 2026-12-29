// @flags /O2 /Gr
// Gets player colors for the menus, HUD and scoreboard and chooses unique player names for the network session.
// The multiplayer globals supply team colors and fallback names.

#include "base_definitions.h"
#include "globals.h"
#include "real_math_types.h"
#include "player_team_colors.h"
#include "player_profile_storage.h"
#include "string_id_numbers.h"
#include "localized_string_tables.h"
#include "multiplayer_globals.h"
#include <wchar.h>

enum
{
	k_random_player_name_count = 100,
	k_player_name_attempt_limit = 100
};

// Use pink if the multiplayer tag or the requested team color is missing.
color3f const *g_color_rgb_pink = &g_color_opaque_pink.rgb;

// Returns the team color from the multiplayer globals tag, falling back to pink for a missing tag or invalid team.
// @retail 0x7f720
color3f team_get_color(short team)
{
	short team_index = (short)team;
	long multiplayer_globals_index = g_globals_tag->multiplayer_globals_tag_index;
	color3f result = *g_color_rgb_pink;

	if (multiplayer_globals_index != NONE)
	{
		s_multiplayer_globals_element *universal =
			((s_multiplayer_globals *)g_tag_instances[multiplayer_globals_index & k_tag_index_mask].bytes)->universal;

		if (team_index >= 0 && team_index < universal->team_color_count)
		{
			result = universal->team_colors[team_index];
		}
	}

	return result;
}

// Gets the player's colors from the appearance and team. With use_default the first two colors are white.
// Otherwise NONE keeps the player's colors, and a team puts its color first and the player's first color second.
// @retail 0x7f790
void player_get_appearance_colors(short team_index, bool use_default, s_player_appearance const *appearance, color3f *colors)
{
	colors[0] = player_color_from_index(appearance->colors[0]);
	colors[1] = player_color_from_index(appearance->colors[1]);
	colors[2] = player_color_from_index(appearance->colors[2]);
	colors[3] = player_color_from_index(appearance->colors[3]);

	if (use_default)
	{
		// The shared white triple is declared as a point, with one coordinate per color channel.
		colors[0] = *(color3f const *)g_color_rgb_white;
		colors[1] = *(color3f const *)g_color_rgb_white;
	}
	else
	{
		// The full argument is read to match the original's code. Only the low half is the team index.
		long team = *(volatile long *)&team_index;
		if ((short)team != NONE)
		{
			colors[0] = team_get_color(team);
			colors[1] = player_color_from_index(appearance->colors[0]);
		}
	}
}

// Writes a random player name from the multiplayer globals to name and returns true, even if the lookup gives an
// empty string. Uses the string ID of a number from 0 to 99 to look up the name.
// Capacity is in characters and includes the terminator.
// Returns false and leaves name untouched if the name list is unavailable.
// @retail 0x7f5b0
bool player_name_choose_random(word *name, long capacity)
{
	bool result = false;
	word text[k_localized_text_capacity];
	if (g_globals_tag && g_globals_tag->multiplayer_globals_tag_index != NONE)
	{
		s_multiplayer_globals *settings =
			(s_multiplayer_globals *)g_tag_instances[g_globals_tag->multiplayer_globals_tag_index & k_tag_index_mask].bytes;
		if (settings->universal_count > 0)
		{
			s_multiplayer_globals_element *universal = settings->universal;
			if (universal->player_names.tag_index != NONE)
			{
				// Scale a sample from the local seed to select a numbered name.
				g_random_seeds->local_seed = k_random_multiplier * g_random_seeds->local_seed + k_random_increment;
				short name_index = (short)(((g_random_seeds->local_seed >> (long)k_random_result_shift) *
					k_random_player_name_count) >> (long)k_random_result_shift);
				text[0] = 0;
				localized_text_copy(universal->player_names.tag_index, string_get_number_handle(name_index), text);
				wcsncpy((wchar_t *)name, (const wchar_t *)text, capacity - 1);
				name[capacity - 1] = 0;
				result = true;
			}
		}
	}
	return result;
}

// Writes a player name that differs from every supplied name after truncation and returns true.
// Tries the requested name if nonempty, then random names. Clears the output before reading the request.
// Returns false if the attempt limit is reached or the list is needed but unavailable.
// On failure the buffer holds the last candidate, or an empty string if none was tried.
// @retail 0x7f660
bool __stdcall player_name_choose_unique(
	wchar_t *name, long capacity, const wchar_t *requested, long count, const wchar_t **names)
{
	long attempt = 0;
	bool result = false;
	wcsncpy(name, L"", capacity - 1);
	name[capacity - 1] = 0;
	for (; attempt < k_player_name_attempt_limit; attempt++)
	{
		if (attempt == 0 && requested && wcslen(requested) > 0)
		{
			wcsncpy(name, requested, capacity - 1);
			name[capacity - 1] = 0;
		}
		else if (!player_name_choose_random((word *)name, capacity))
			break;
		result = true;
		for (long player = 0; player < count; player++)
		{
			const wchar_t *other_name = names[player];
			if (!wcscmp(other_name, name))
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
