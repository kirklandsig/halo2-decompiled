// @flags /O2 /arch:SSE /Gr
/* The console loads signed preferences from z:\preferences.dat at startup.
   Changes to the current settings are written asynchronously from a separate copy. */

#include "base_definitions.h"
#include "async.h"
#include "saved_preferences.h"
#include "globals.h"
#include "game_variant_validation.h"
#include <xtl.h>
#include <string.h>

bool signature_calculate_end(XCALCSIG_SIGNATURE *signature);

extern HANDLE g_content_signature_handle;

/* The signature covers 0x1e8 bytes starting with the version, excluding the signature itself. */
#define PREFERENCES_DATA(preferences) (&(preferences)->version)
#define k_preferences_data_size (sizeof(s_global_preferences) - sizeof(XCALCSIG_SIGNATURE))
#define k_preferences_version 8

char const *g_global_preferences_path = "z:\\preferences.dat";

s_global_preferences_globals global_preferences_globals;

long memory_compare_blocks(void const *a, void const *b, long size);

void global_preferences_write_if_changed(void);

bool __stdcall game_variant_find_by_name(word const *name, s_game_variant *variant, long *file_index);
void localized_text_copy(long tag_index, long string_handle, word *buffer);

struct s_preferences_name_entry
{
	byte unknown00[0x1c];
	long string_index;
};
struct s_preferences_name_table
{
	long count;
	s_preferences_name_entry *entries;
};

// Looks up the last variant by name and returns its file index. If the lookup fails,
// the buffer receives default Slayer settings and the function returns NONE.
// @retail 0x120e70
long __stdcall global_preferences_get_game_variant(byte *buffer)
{
	long file_index = NONE;
	if (!game_variant_find_by_name((word const *)global_preferences_globals.current.names[4], (s_game_variant *)buffer, &file_index))
	{
		// The union aligns the default variant to match the original code.
		union
		{
			s_game_variant value;
			unsigned __int64 alignment[0x130 / 8];
		} defaults;
		word name[0x100];
		memset(&defaults.value, 0, sizeof(defaults.value));
		name[0] = 0;
		if (g_globals_tag && g_globals_tag->index != NONE)
		{
			s_preferences_name_table *table = (s_preferences_name_table *)g_tag_instances[g_globals_tag->index & 0xffff].bytes;
			if (table->entries->string_index != NONE)
				localized_text_copy(table->entries->string_index, 0xe000780, name);
		}
		s_game_variant &result = defaults.value;
		wcsncpy(result.name, name, 0x1f);
		result.name[0x1f] = 0;
		result.engine_type = 2;
		result.preset_text_index = -1;
		result.rule_flags &= ~1;
		result.rule_flags = (result.rule_flags & 0xffff8f9b) | 0xf9a;
		result.round_limit = 0;
		result.score_limit = 0x19;
		result.round_time_limit = 0x1e0;
		result.unknown58 = 0;
		result.unknown74 = 0x10;
		result.living_player_limit = 0x10;
		result.starting_lives = 0;
		result.respawn_time = 5;
		result.suicide_penalty_time = 5;
		result.shield_mode = 0;
		result.team_scoring = 0;
		result.team_respawn_mode = 2;
		result.betrayal_penalty_time = 10;
		result.unknownb0 = 0;
		result.vehicle_respawn_rate = 0;
		result.first_vehicle_choice = 0;
		result.second_vehicle_choice = 0;
		result.third_vehicle_choice = 0;
		result.fourth_vehicle_choice = 0;
		result.fifth_vehicle_choice = 0;
		result.sixth_vehicle_choice = 0;
		result.seventh_vehicle_choice = 0;
		result.map_pickup_palette = 0;
		result.weapon_respawn_rate = 0;
		result.primary_starting_weapon = 0;
		result.secondary_starting_weapon = 0;
		result.engine_flags = (result.engine_flags & ~5) | 2;
		*(s_game_variant *)buffer = result;
		return NONE;
	}
	return file_index;
}

// Waits for any pending write before saving newer changes and flushing the file.
// @retail 0x120d80
void global_preferences_flush(void)
{
	if (global_preferences_globals.file.handle != INVALID_HANDLE_VALUE)
	{
		async_wait_until_done(&global_preferences_globals.done, false);
		if (global_preferences_globals.dirty)
			global_preferences_write_if_changed();
		async_wait_until_done(&global_preferences_globals.done, false);
		async_flush_file_blocking(global_preferences_globals.file, 8);
	}
}

// Remembers the name of the profile a controller uses, to be saved with the preferences.
// @retail 0x120df0
void global_preferences_set_profile_name(long index, wchar_t const *name)
{
	wchar_t *profile_name = global_preferences_globals.current.names[index];

	wcsncpy(profile_name, name, 31);
	profile_name[31] = 0;
	global_preferences_globals.dirty = true;
}

struct s_player_profile_settings;
bool player_profile_find_by_name(wchar_t const *name, s_player_profile_settings *settings, long *file_index);

// Finds the saved profile whose name the preferences keep for a controller.
// @retail 0x120e20
void global_preferences_get_profile_index(long *profile_index, long controller_index)
{
	player_profile_find_by_name(global_preferences_globals.current.names[controller_index], NULL, profile_index);
}

// @retail 0x120e40
void global_preferences_set_game_variant_name(wchar_t const *name)
{
	wcsncpy(global_preferences_globals.current.names[4], name, 31);
	global_preferences_globals.current.names[4][31] = 0;
	global_preferences_globals.dirty = true;
}

// Remembers the index of the playlist chosen last, unless it is -1.
// @retail 0x121040
void global_preferences_set_playlist(long value)
{
	if (value != NONE)
	{
		global_preferences_globals.current.last_playlist_selection = value;
		global_preferences_globals.dirty = true;
	}
}

// Remembers the difficulty chosen for the solo campaign, kept between 0 and 3.
// @retail 0x121060
void global_preferences_set_solo_difficulty(long value)
{
	if (value < 0)
		global_preferences_globals.current.solo_difficulty = 0;
	else
	{
		global_preferences_globals.current.solo_difficulty = 3;
		if (!(value > 3))
			global_preferences_globals.current.solo_difficulty = value;
	}
	global_preferences_globals.dirty = true;
}

// @retail 0x1210a0
void global_preferences_get_solo_difficulty(long *value)
{
	*value = global_preferences_globals.current.solo_difficulty < 0 ? 0 :
		(global_preferences_globals.current.solo_difficulty > 3 ? 3 : global_preferences_globals.current.solo_difficulty);
}

// Remembers the campaign difficulty chosen in the lobby, kept between 0 and 3.
// @retail 0x1210c0
void global_preferences_set_lobby_difficulty(long value)
{
	if (value < 0)
		global_preferences_globals.current.lobby_difficulty = 0;
	else
	{
		global_preferences_globals.current.lobby_difficulty = 3;
		if (!(value > 3))
			global_preferences_globals.current.lobby_difficulty = value;
	}
	global_preferences_globals.dirty = true;
}

// @retail 0x121100
void global_preferences_get_lobby_difficulty(long *value)
{
	*value = global_preferences_globals.current.lobby_difficulty < 0 ? 0 :
		(global_preferences_globals.current.lobby_difficulty > 3 ? 3 : global_preferences_globals.current.lobby_difficulty);
}

// Only changed data needs a new signature. Once the previous write finishes, the dirty flag
// clears even if signing fails or the file is unavailable.
// @retail 0x121120
void global_preferences_write_if_changed(void)
{
	if (global_preferences_globals.dirty && global_preferences_globals.done)
	{
		long difference = memory_compare_blocks(PREFERENCES_DATA(&global_preferences_globals.current), PREFERENCES_DATA(&global_preferences_globals.saved), k_preferences_data_size);
		if (difference != 0)
		{
			XCALCSIG_SIGNATURE signature;
			bool signed_data;

			memcpy(PREFERENCES_DATA(&global_preferences_globals.saved), PREFERENCES_DATA(&global_preferences_globals.current), k_preferences_data_size);
			signed_data = false;
			g_content_signature_handle = XCalculateSignatureBegin(XCALCSIG_FLAG_NON_ROAMABLE);
			if (g_content_signature_handle != INVALID_HANDLE_VALUE &&
				XCalculateSignatureUpdate(g_content_signature_handle, (BYTE const *)PREFERENCES_DATA(&global_preferences_globals.saved), k_preferences_data_size) == ERROR_SUCCESS)
			{
				signed_data = signature_calculate_end(&signature);
			}
			if (global_preferences_globals.file.handle != INVALID_HANDLE_VALUE && signed_data)
			{
				s_file_write_flags flags(1);

				global_preferences_globals.saved.signature = signature;
				global_preferences_globals.write_task = async_write_queue_task(global_preferences_globals.file, &global_preferences_globals.saved, sizeof(global_preferences_globals.saved), 0, flags, 8, 2, NULL, &global_preferences_globals.done);
			}
		}
		global_preferences_globals.dirty = false;
	}
}

// @retail 0x121220
void global_preferences_set_defaults(void)
{
	memset(&global_preferences_globals.current, 0, sizeof(global_preferences_globals.current));
	global_preferences_globals.current.map_cache_language = NONE;
	global_preferences_globals.current.font_cache_language = NONE;
	global_preferences_globals.current.version = k_preferences_version;
	global_preferences_globals.current.map_cache_version = 0;
	global_preferences_globals.current.solo_difficulty = 1;
	global_preferences_globals.current.lobby_difficulty = 1;
	memset(PREFERENCES_DATA(&global_preferences_globals.saved), 0, k_preferences_data_size);
	global_preferences_globals.dirty = true;
}

// Checks languages, menu choices and sample bounds. The variant name is terminated in the
// supplied record, but the four profile names are terminated in the current settings.
// @retail 0x121280
void global_preferences_verify(s_global_preferences *preferences)
{
	preferences->names[4][31] = 0;
	for (long i = 0; i < 4; i++)
		global_preferences_globals.current.names[i][31] = 0;

	if (preferences->map_cache_language < 0 || preferences->map_cache_language >= 9)
		preferences->map_cache_language = NONE;
	if (preferences->font_cache_language < 0 || preferences->font_cache_language >= 9)
		preferences->font_cache_language = NONE;
	preferences->last_playlist_selection = preferences->last_playlist_selection < 0 ? 0 : (preferences->last_playlist_selection > 15 ? 15 : preferences->last_playlist_selection);
	preferences->solo_difficulty = preferences->solo_difficulty < 0 ? 0 : (preferences->solo_difficulty > 3 ? 3 : preferences->solo_difficulty);
	preferences->lobby_difficulty = preferences->lobby_difficulty < 0 ? 0 : (preferences->lobby_difficulty > 3 ? 3 : preferences->lobby_difficulty);
	if (preferences->probe_samples[0] < 0 || (dword)preferences->probe_samples[0] > 8 ||
		preferences->session_bandwidth_samples[0] < 0 || (dword)preferences->session_bandwidth_samples[0] > 8)
	{
		memset(preferences->probe_samples, 0, sizeof(preferences->probe_samples) + sizeof(preferences->session_bandwidth_samples));
	}
}

// A short read, a version mismatch or a bad signature restores defaults. If the file opened,
// the game tries to save those defaults and queues a resize to one preferences record.
// @retail 0x121350
void global_preferences_initialize(void)
{
	if (!global_preferences_globals.initialized)
	{
		global_preferences_globals.initialized = true;
		async_open_queue_task(g_global_preferences_path, 3, 3, 4, 8, 6, &global_preferences_globals.file, &global_preferences_globals.done);
		async_wait_until_done(&global_preferences_globals.done, false);
		if (global_preferences_globals.file.handle != INVALID_HANDLE_VALUE)
		{
			s_global_preferences preferences;
			XCALCSIG_SIGNATURE signature;
			dword bytes_read;
			bool valid;

			async_read_queue_task(global_preferences_globals.file, &preferences, sizeof(preferences), 0, 8, 6, &bytes_read, &global_preferences_globals.done);
			async_wait_until_done(&global_preferences_globals.done, false);

			bool signed_data = false;
			g_content_signature_handle = XCalculateSignatureBegin(XCALCSIG_FLAG_NON_ROAMABLE);
			if (g_content_signature_handle != INVALID_HANDLE_VALUE &&
				XCalculateSignatureUpdate(g_content_signature_handle, (BYTE const *)PREFERENCES_DATA(&preferences), k_preferences_data_size) == ERROR_SUCCESS)
			{
				signed_data = signature_calculate_end(&signature);
			}
			valid = true;
			valid &= preferences.version == k_preferences_version;
			valid &= signed_data && memcmp(&signature, &preferences.signature, sizeof(signature)) == 0;
			bool const &header_checked = valid;
			valid = header_checked & (bytes_read == sizeof(preferences));
			if (valid)
			{
				global_preferences_verify(&preferences);
				global_preferences_globals.done = true;
				global_preferences_globals.current = preferences;
				memcpy(PREFERENCES_DATA(&global_preferences_globals.saved), PREFERENCES_DATA(&global_preferences_globals.current), k_preferences_data_size);
				return;
			}
		}
		global_preferences_set_defaults();
		if (global_preferences_globals.file.handle != INVALID_HANDLE_VALUE)
		{
			global_preferences_flush();
			global_preferences_globals.write_task = async_resize_queue_task(global_preferences_globals.file, sizeof(s_global_preferences), 8, 2, NULL, &global_preferences_globals.done);
		}
	}
}
