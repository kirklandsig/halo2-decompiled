// @flags /O2 /Gr
/* The player profiles, each kept in a saved game file of type 0 under the player's name: making one with a
   random appearance, filling in the defaults of a guest, finding, reading and repairing one, and saving it.
   Also looks up the colors that a player's appearance names. */

#include "base_definitions.h"
#include "globals.h"
#include "real_math_types.h"
#include "saved_game_file_tasks.h"
#include "player_profile_storage.h"
#include "bit_vector.h"
#include <string.h>
#include <wchar.h>

/* The table of player colors in the globals tag. */
struct s_color_table_view
{
	byte unknown00[0x160];
	long color_count;
	color3f *colors;
};

/* Copies at most count characters and ends the copy with a zero, so the destination needs one more. */
static inline wchar_t *wide_string_copy(wchar_t *destination, wchar_t const *source, long count)
{
	wcsncpy(destination, source, count);
	destination[count] = 0;
	return destination;
}

struct s_entry_b;
s_entry_b *level_find_campaign_definition(long key);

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

/* Gets the highest of the profile's four keys that belongs to a campaign level, and the place of that key
   among the four. The last tie wins. The results are NONE and 1 when there is no match. */
// @retail 0x1a06f0
void player_profile_get_highest_key(s_player_profile *profile, long *best_key, long *best_index)
{
	long i;

	*best_key = NONE;
	*best_index = 1;
	for (i = 0; i < 4; i++)
	{
		long key = profile->keys[i];

		if (key != NONE && level_find_campaign_definition(key) && *best_key <= key)
		{
			*best_key = key;
			*best_index = i;
		}
	}
}

/* Clears a profile to the defaults, without a name. The volatile stores are there to match the original's
   code. */
// @retail 0x1a0750
void player_profile_clear_to_defaults(s_player_profile *profile)
{
	memset(profile, 0, sizeof(s_player_profile));
	*(volatile char *)&profile->appearance.colors[0] = 10;
	*(volatile char *)&profile->appearance.colors[1] = 0;
	*(volatile char *)&profile->appearance.colors[2] = 0;
	*(volatile char *)&profile->appearance.colors[3] = 10;
	profile->appearance.emblem_foreground = 0;
	profile->appearance.emblem_background = 0;
	bit_vector_set(&profile->flags, 0, true);
	profile->look_sensitivity = 3;
	profile->type_flags = 0;
	profile->button_layout = 0;
	profile->thumbstick_layout = 0;
}

/* Clears a profile to the defaults and names it "Guest". Type 1 differs from type 0 in its inverted look. */
// @retail 0x1a07b0
void player_profile_initialize(s_player_profile *profile, long type)
{
	memset(profile, 0, sizeof(s_player_profile));
	wide_string_copy(profile->name, L"Guest", 31);
	profile->appearance.colors[0] = 10;
	profile->appearance.colors[1] = 0;
	profile->appearance.colors[2] = 0;
	char *color3 = &profile->appearance.colors[3];
	*color3 = 10;
	profile->appearance.emblem_foreground = 0;
	profile->appearance.emblem_background = 0;
	dword *flags = &profile->flags;
	*flags |= 1;
	profile->look_sensitivity = 3;
	profile->type_flags = 0;
	switch (type)
	{
	case 0:
		profile->button_layout = 0;
		profile->thumbstick_layout = 0;
		break;
	case 1:
		profile->button_layout = 0;
		profile->thumbstick_layout = 0;
		{
			dword *type_flags = &profile->type_flags;
			*type_flags |= 1;
		}
		break;
	}
}

/* saved_game_file_read_synchronous writes the file, in spite of its name, and waits until that is done. */
bool saved_game_file_read_blocking(long file_index, void *buffer, long size);
bool saved_game_file_read_synchronous(long file_index, void *buffer, long size, wchar_t *name);

struct s_player_appearance;
bool player_appearance_is_valid(s_player_appearance *appearance);

/* The type under which the sign-in screens know s_player_profile. */
struct s_player_profile_settings;

/* Reads a profile from its saved game file. Afterwards it ends the name, sets a wrong subtitle setting to 0
   and clears an invalid appearance, even if the read failed. */
// @retail 0x1a0850
bool player_profile_fetch(long file_index, s_player_profile *profile)
{
	s_player_profile file_profile;
	bool result = saved_game_file_read_blocking(file_index, &file_profile, sizeof(file_profile));

	if (result)
		*profile = file_profile;
	wchar_t *name = profile->name;
	name[31] = 0;
	if (profile->subtitles >= 3)
		profile->subtitles = 0;
	if (!player_appearance_is_valid((s_player_appearance *)&profile->appearance))
		memset(&profile->appearance, 0, sizeof(profile->appearance));
	return result;
}

/* Gets the profile saved in a file, or the guest's profile for NONE. */
// @retail 0x1a0540
bool player_profile_load(long file_index, s_player_profile_settings *settings)
{
	s_player_profile *profile = (s_player_profile *)settings;

	if (file_index == NONE)
	{
		player_profile_initialize(profile, 0);
		return true;
	}
	return player_profile_fetch(file_index, profile);
}

/* Writes a profile to its saved game file, under the name in the profile, and waits until that is done. */
// @retail 0x1a0660
bool player_profile_store(long file_index, s_player_profile *profile)
{
	if (file_index != NONE)
	{
		return saved_game_file_read_synchronous(file_index, profile, sizeof(s_player_profile), profile->name);
	}
	else
	{
		return false;
	}
}

void __stdcall saved_game_list_by_type(long controller, long type, word *capacity, long *indices, bool include_cached);
word *saved_game_copy_file_title(long file_index, word *name);

/* Finds the profile file with a name, ignoring case, and loads it if the caller wants the settings. An empty
   name succeeds only when settings are requested and gives the guest's profile without a file. */
// @retail 0x1a0560
bool player_profile_find_by_name(wchar_t const *name, s_player_profile_settings *settings, long *file_index)
{
	long count = 4096;
	wchar_t file_name_buffer[128];
	long indices[4096];
	bool result = false;
	if (file_index)
		*file_index = NONE;
	if (*name)
	{
		saved_game_list_by_type(255, 0, (word *)&count, indices, true);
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
		player_profile_initialize((s_player_profile *)settings, 0);
		result = true;
	}
	return result;
}

long saved_game_file_allocate_disk_slot(long type, wchar_t const *name);
void __stdcall saved_game_file_remove_from_storage(long file_index);

/* Returns a random number from 0 to below the range and steps the seed in g_random_seeds. */
PRIVATE inline long player_profile_random(long range)
{
	g_random_seeds->seed = g_random_seeds->seed * 1664525 + 1013904223;
	return (long)(g_random_seeds->seed >> 16) % range;
}

/* Makes a profile file under a name, with the defaults and a random appearance. Returns its file index, or
   NONE on failure. The controller index is not used. */
// @retail 0x1a03a0 standard
long __stdcall player_profile_make(long controller_index, word *name)
{
	s_player_profile profile;
	long file_index = saved_game_file_allocate_disk_slot(0, (wchar_t const *)name);
	if (file_index != NONE)
	{
		player_profile_initialize(&profile, 0);
		profile.flags = 0;
		profile.appearance.colors[0] = (byte)player_profile_random(16);
		profile.appearance.colors[1] = (byte)player_profile_random(16);
		profile.appearance.colors[2] = (byte)player_profile_random(16);
		profile.appearance.colors[3] = (byte)player_profile_random(16);
		profile.appearance.emblem_foreground = (byte)player_profile_random(64);
		profile.appearance.emblem_background = (byte)player_profile_random(32);
		wide_string_copy(profile.name, (wchar_t const *)name, 31);
		profile.keys[0] = NONE;
		profile.keys[1] = NONE;
		profile.keys[2] = NONE;
		profile.keys[3] = NONE;
		if (!saved_game_file_read_synchronous(file_index, &profile, sizeof(profile), profile.name))
		{
			saved_game_file_remove_from_storage(file_index);
			return NONE;
		}
	}
	return file_index;
}

bool saved_game_file_write_async(long file_index, wchar_t const *name, void *buffer, dword size, s_saved_game_file_task *task);

/* Starts writing a profile to its saved game file. The task tells when the write is done. */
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
