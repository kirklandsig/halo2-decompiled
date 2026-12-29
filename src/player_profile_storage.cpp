// @flags /O2 /Gr
/* Creates, finds, reads, repairs and saves player profiles. player_profile_load reads a profile,
   player_profile_store saves one and player_profile_make creates the file of a new one. A guest starts with
   the default settings but has no file. Also looks up appearance colors and the furthest campaign level. */

#include "saved_game_variant_types.h"
#include "base_definitions.h"
#include "globals.h"
#include "real_math_types.h"
#include "player_profile_storage.h"
#include "settings_menu_rows.h"
#include "bit_vector.h"
#include <string.h>
#include <wchar.h>
#include "level_catalog.h"
#include "game_loop.h"
#include "saved_game_storage.h"
#include "player_configuration_checks.h"
#include "saved_game_catalog.h"
#include "saved_game_file_writes.h"
#include "saved_game_file_reads.h"

enum
{
	_profile_normal_look = 0,
	_profile_inverted_look = 1,
	k_default_profile_outer_color = 10, // First and last color slots.
	k_default_profile_inner_color = 0,
	k_default_profile_emblem = 0,
	k_default_look_sensitivity = 3,
	k_default_thumbstick_layout = 0,
	k_default_profile_controller_flags = 0,
	k_new_profile_flags = 0
};

// The globals tag, read here only for its table of player colors. The table precedes the multiplayer
// globals reference, among the bytes that s_tag_header_globals in globals.h leaves unknown.
struct s_color_table_view
{
	byte unknown00[0x160];
	long color_count;
	color3f *colors;
};

CHECK_OFFSET(s_color_table_view, color_count, 0x160);
CHECK_OFFSET(s_color_table_view, colors, 0x164);

/* Copies at most count characters and ends the copy with a zero, so the destination needs one more.
   Returns the destination. */
static inline wchar_t *wide_string_copy(wchar_t *destination, wchar_t const *source, long count)
{
	wcsncpy(destination, source, count);
	destination[count] = 0;
	return destination;
}

/* Returns a color of the globals tag's table, or white when the index is out of range or no scenario is
   loaded. */
// @retail 0x1a06a0
color3f player_color_from_index(long index)
{
	color3f result = *(color3f *)g_color_rgb_white;

	if (g_scenario)
	{
		s_color_table_view *table = (s_color_table_view *)g_globals_tag;

		if (index >= 0 && index < table->color_count)
			result = table->colors[index];
	}
	return result;
}

// Finds the furthest campaign level in a profile and the difficulty at which it was reached. The highest known
// map ID counts as furthest, with ties going to the harder difficulty. Without saved progress the results are
// NONE and normal difficulty.
// @retail 0x1a06f0
void player_profile_get_furthest_level(s_player_profile *profile, long *best_map_id, long *best_difficulty)
{
	long difficulty;

	*best_map_id = NONE;
	*best_difficulty = _game_difficulty_normal;
	for (difficulty = 0; difficulty < k_game_difficulty_count; difficulty++)
	{
		long map_id = profile->furthest_levels[difficulty];

		if (map_id != NONE && level_find_campaign_definition(map_id) && *best_map_id <= map_id)
		{
			*best_map_id = map_id;
			*best_difficulty = difficulty;
		}
	}
}

// Resets a profile to the defaults and leaves its name empty. The catalog supplies the built-in profile's
// localized name afterward. The volatile stores are there to match the original's code.
// @retail 0x1a0750
void player_profile_clear_to_defaults(s_player_profile *profile)
{
	memset(profile, 0, sizeof(s_player_profile));
	*(volatile char *)&profile->appearance.colors[0] = k_default_profile_outer_color;
	*(volatile char *)&profile->appearance.colors[1] = k_default_profile_inner_color;
	*(volatile char *)&profile->appearance.colors[2] = k_default_profile_inner_color;
	*(volatile char *)&profile->appearance.colors[3] = k_default_profile_outer_color;
	profile->appearance.emblem_foreground = k_default_profile_emblem;
	profile->appearance.emblem_background = k_default_profile_emblem;
	bit_vector_set(&profile->profile_flags, _profile_default_bit, true);
	profile->look_sensitivity = k_default_look_sensitivity;
	profile->controller_flags = k_default_profile_controller_flags;
	profile->button_layout = _button_layout_default;
	profile->thumbstick_layout = k_default_thumbstick_layout;
}

// Initialize Guest with normal or inverted vertical look. New profile files also start here.
// @retail 0x1a07b0
void player_profile_initialize(s_player_profile *profile, long look_direction)
{
	memset(profile, 0, sizeof(s_player_profile));
	wide_string_copy(profile->name, L"Guest", k_saved_profile_name_capacity - 1);
	profile->appearance.colors[0] = k_default_profile_outer_color;
	profile->appearance.colors[1] = k_default_profile_inner_color;
	profile->appearance.colors[2] = k_default_profile_inner_color;
	// Keep the last color and flag writes through pointers for the original store order.
	char *last_color = &profile->appearance.colors[3];
	*last_color = k_default_profile_outer_color;
	profile->appearance.emblem_foreground = k_default_profile_emblem;
	profile->appearance.emblem_background = k_default_profile_emblem;
	dword *flags = &profile->profile_flags;
	*flags |= k_profile_default_flag;
	profile->look_sensitivity = k_default_look_sensitivity;
	profile->controller_flags = k_default_profile_controller_flags;
	switch (look_direction)
	{
	case _profile_normal_look:
		profile->button_layout = _button_layout_default;
		profile->thumbstick_layout = k_default_thumbstick_layout;
		break;
	case _profile_inverted_look:
		profile->button_layout = _button_layout_default;
		profile->thumbstick_layout = k_default_thumbstick_layout;
		{
			dword *controller_flags = &profile->controller_flags;
			*controller_flags |= k_profile_invert_look_flag;
		}
		break;
	}
}

// Reads a saved profile and returns true if the read succeeds.
// It terminates the name and repairs invalid subtitles and appearance.
// If the read fails, it applies those repairs to the caller's existing profile.
// @retail 0x1a0850
bool player_profile_fetch(long file_index, s_player_profile *profile)
{
	s_player_profile file_profile;
	bool result = saved_game_file_read_blocking(file_index, &file_profile, sizeof(file_profile));

	if (result)
		*profile = file_profile;
	wchar_t *name = profile->name;
	name[k_saved_profile_name_capacity - 1] = 0;
	if (profile->subtitles >= k_subtitle_setting_count)
		profile->subtitles = _subtitle_setting_default;
	if (!player_appearance_is_valid(&profile->appearance))
		memset(&profile->appearance, 0, sizeof(profile->appearance));
	return result;
}

/* Returns true if it loads the saved profile or supplies Guest for NONE.
   A failed read returns false but still repairs the caller's existing settings. */
// @retail 0x1a0540
bool player_profile_load(long file_index, s_player_profile_settings *settings)
{
	s_player_profile *profile = (s_player_profile *)settings;

	if (file_index == NONE)
	{
		player_profile_initialize(profile, _profile_normal_look);
		return true;
	}
	return player_profile_fetch(file_index, profile);
}

/* Writes the profile under its own name, waits for the write to finish and returns true on success.
   Returns false for NONE or a failed write. */
// @retail 0x1a0660
bool player_profile_store(long file_index, s_player_profile *profile)
{
	if (file_index != NONE)
	{
		return saved_game_file_write_synchronous(file_index, profile, sizeof(s_player_profile), profile->name);
	}
	else
	{
		return false;
	}
}

// Returns true if it finds the named profile and any requested load succeeds.
// It searches the hard disk and the built-in profiles. It stops at the first case-insensitive match
// even if loading fails. An empty name requires settings and gives Guest without a file.
// @retail 0x1a0560
bool player_profile_find_by_name(wchar_t const *name, s_player_profile_settings *settings, long *file_index)
{
	long count = k_saved_game_location_count;
	wchar_t file_name_buffer[k_saved_game_title_capacity];
	long indices[k_saved_game_location_count];
	bool result = false;
	if (file_index)
		*file_index = NONE;
	if (*name)
	{
		// The low word holds the capacity on entry and the number of profiles listed on return.
		saved_game_list_by_type(k_saved_game_no_controller, _saved_game_type_profile, (word *)&count, indices, true);
		for (long index = 0; index < (word)count; index++)
		{
			wchar_t const *file_name = (wchar_t *)saved_game_copy_file_title(indices[index], (word *)file_name_buffer);
			if (!_wcsicmp(file_name, name))
			{
				result = true;
				if (settings)
				{
					bool loaded = player_profile_load(indices[index], settings);
					result = loaded;
				}
				if (result && file_index)
					*file_index = indices[index];
				break;
			}
		}
	}
	else if (settings)
	{
		player_profile_initialize((s_player_profile *)settings, _profile_normal_look);
		result = true;
	}
	return result;
}

// Returns a random number from zero through range minus one.
// Each color and emblem choice advances the game random seed once.
PRIVATE inline long player_profile_random(long range)
{
	g_random_seeds->local_seed = g_random_seeds->local_seed * k_random_multiplier + k_random_increment;
	return (long)(g_random_seeds->local_seed >> (long)k_random_result_shift) % range;
}

/* Makes a profile file under a name, with the defaults and a random appearance. Returns its file index, or
   NONE on failure. The controller index is not used. */
// @retail 0x1a03a0 standard
long __stdcall player_profile_make(long controller_index, word *name)
{
	s_player_profile profile;
	long file_index = saved_game_file_allocate_disk_slot(_saved_game_type_profile, (wchar_t const *)name);
	if (file_index != NONE)
	{
		player_profile_initialize(&profile, _profile_normal_look);

		// A saved profile starts with random colors and no campaign progress.
		profile.profile_flags = k_new_profile_flags;
		profile.appearance.colors[0] = (byte)player_profile_random(k_random_profile_color_count);
		profile.appearance.colors[1] = (byte)player_profile_random(k_random_profile_color_count);
		profile.appearance.colors[2] = (byte)player_profile_random(k_random_profile_color_count);
		profile.appearance.colors[3] = (byte)player_profile_random(k_random_profile_color_count);
		profile.appearance.emblem_foreground = (byte)player_profile_random(k_player_emblem_foreground_count);
		profile.appearance.emblem_background = (byte)player_profile_random(k_player_emblem_background_count);
		wide_string_copy(profile.name, (wchar_t const *)name, k_saved_profile_name_capacity - 1);

		profile.furthest_levels[_game_difficulty_easy] = NONE;
		profile.furthest_levels[_game_difficulty_normal] = NONE;
		profile.furthest_levels[_game_difficulty_heroic] = NONE;
		profile.furthest_levels[_game_difficulty_legendary] = NONE;

		// Release the new slot if the first save fails.
		if (!saved_game_file_write_synchronous(file_index, &profile, sizeof(profile), profile.name))
		{
			saved_game_file_remove_from_storage(file_index);
			return NONE;
		}
	}
	return file_index;
}

/* Returns true if it starts writing the profile to its saved game file. Returns false for NONE
   or if the write cannot start. The write reads the profile and updates the task until it finishes,
   so both have to stay intact until then. */
// @retail 0x1a0680
bool player_profile_store_async(s_player_profile *profile, long file_index, s_saved_game_file_task *task)
{
	bool result;
	if (file_index != NONE)
		result = saved_game_file_write_async(file_index, profile->name, profile, sizeof(s_player_profile), task);
	else
		result = false;
	return result;
}
