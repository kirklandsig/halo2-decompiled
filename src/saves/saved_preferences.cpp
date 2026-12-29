// @flags /O2 /arch:SSE /Gr
/* The console loads signed preferences from z:\preferences.dat at startup.
   Changes to the current settings are written asynchronously from a separate copy.
   Loading begins in global_preferences_initialize at the end of the file, saving in
   global_preferences_write_if_changed. Other functions flush the file, reset or check the whole record,
   or read and change individual settings. */

#include "string_handles.h"
#include "saved_game_variant_types.h"
#include "base_definitions.h"
#include "languages.h"
#include "async.h"
#include "async_file_tasks.h"
#include "saved_preferences.h"
#include "globals.h"
#include "game_loop.h"
#include "game_variant_validation.h"
#include <xtl.h>
#include <string.h>
#include "cseries_memory.h"
#include "saved_game_catalog.h"
#include "localized_string_tables.h"
#include "player_profile_storage.h"

bool signature_calculate_end(XCALCSIG_SIGNATURE *signature);

extern HANDLE g_content_signature_handle;

/* The signature covers 0x1e8 bytes starting with the version, excluding the signature itself. */
#define PREFERENCES_DATA(preferences) (&(preferences)->version)
#define k_preferences_data_size (sizeof(s_global_preferences) - sizeof(XCALCSIG_SIGNATURE))
#define k_preferences_version 8

enum
{
	k_preferences_write_priority = 2,       /* writes and resizes, which a flush waits for */
	k_last_playlist_index = 15
};

char const *g_global_preferences_path = "z:\\preferences.dat";

s_global_preferences_globals global_preferences_globals;

void global_preferences_write_if_changed(void);

// Loads the variant that was chosen last and returns its file index. An empty name or a failed lookup
// gives default Slayer settings and NONE. The lookup itself handles the empty name.
// @retail 0x120e70
long __stdcall global_preferences_get_game_variant(s_game_variant *variant)
{
	long file_index = NONE;
	if (!game_variant_find_by_name(
		(word const *)global_preferences_globals.current.names[k_preferences_game_variant_name],
		variant, &file_index))
	{
		// The union aligns the default variant to match the original code.
		union
		{
			s_game_variant value;
			unsigned __int64 alignment[sizeof(s_game_variant) / 8];
		} defaults;
		word name[k_variant_localized_name_capacity];
		memset(&defaults.value, 0, sizeof(defaults.value));
		// Without the multiplayer strings, Slayer has an empty name.
		name[0] = 0;
		if (g_globals_tag && g_globals_tag->multiplayer_globals_tag_index != NONE)
		{
			s_multiplayer_globals *table =
				(s_multiplayer_globals *)g_tag_instances[g_globals_tag->multiplayer_globals_tag_index & k_tag_index_mask].bytes;
			if (table->universal->string_list_tag_index != NONE)
				localized_text_copy(table->universal->string_list_tag_index, _variant_default_name_slayer, name);
		}
		s_game_variant &result = defaults.value;
		wcsncpy(result.name, name, k_variant_name_limit);
		result.name[k_variant_name_limit] = 0;
		// Everyone plays for themselves in a single round with unlimited lives.
		// Menu settings 0x0e and 0x0f default to 0 and 16. Their effects on play are unknown.
		result.engine_type = _match_engine_slayer;
		result.preset_text_index = NONE;
		result.rule_flags &= ~k_variant_teams_flag;
		result.rule_flags = (result.rule_flags & k_variant_default_keep_mask) | k_variant_default_rules;
		result.round_limit = _variant_single_round;
		result.score_limit = k_variant_default_slayer_score;
		result.round_time_limit = k_variant_default_round_seconds;
		result.menu_setting_0e = 0;
		result.menu_setting_0f = k_variant_setting_0f_limit;
		result.living_player_limit = k_variant_player_limit;
		result.starting_lives = _variant_unlimited_lives;
		result.respawn_time = k_variant_default_respawn_seconds;
		result.suicide_penalty_time = k_variant_default_respawn_seconds;
		result.shield_mode = _variant_normal_shields;
		result.team_scoring = _variant_add_team_points;
		result.team_respawn_mode = _variant_individual_respawn;
		result.betrayal_penalty_time = k_variant_default_betrayal_seconds;
		result.reserved_zero = 0;
		// The map supplies the vehicles, pickups and starting weapons.
		result.vehicle_respawn_rate = _variant_normal_respawn_rate;
		result.first_vehicle_choice = _variant_map_vehicle;
		result.second_vehicle_choice = _variant_map_vehicle;
		result.third_vehicle_choice = _variant_map_vehicle;
		result.fourth_vehicle_choice = _variant_map_vehicle;
		result.fifth_vehicle_choice = _variant_map_vehicle;
		result.sixth_vehicle_choice = _variant_map_vehicle;
		result.seventh_vehicle_choice = _variant_map_vehicle;
		result.map_pickup_palette = _variant_map_pickups;
		result.weapon_respawn_rate = _variant_normal_respawn_rate;
		result.primary_starting_weapon = _variant_map_weapon;
		result.secondary_starting_weapon = _variant_map_weapon;
		result.engine_flags = (result.engine_flags & ~k_slayer_default_off) | k_slayer_default_on;
		*variant = result;
		return NONE;
	}
	return file_index;
}

// Saves newer changes and flushes the file, after any write that is still under way.
// @retail 0x120d80
void global_preferences_flush(void)
{
	if (global_preferences_globals.file.handle != INVALID_HANDLE_VALUE)
	{
		async_wait_until_done(&global_preferences_globals.done, false);
		if (global_preferences_globals.dirty)
			global_preferences_write_if_changed();
		async_wait_until_done(&global_preferences_globals.done, false);
		async_flush_file_blocking(global_preferences_globals.file, _async_category_saved_state);
	}
}

// Remembers the name of the profile a controller uses, to be saved with the preferences.
// @retail 0x120df0
void global_preferences_set_profile_name(long controller_index, wchar_t const *name)
{
	wchar_t *profile_name = global_preferences_globals.current.names[controller_index];

	wcsncpy(profile_name, name, k_preferences_name_length);
	profile_name[k_preferences_name_length] = 0;
	global_preferences_globals.dirty = true;
}

// Writes the index of the controller's last profile, or NONE if the name no longer matches a profile.
// @retail 0x120e20
void global_preferences_get_profile_index(long *profile_index, long controller_index)
{
	player_profile_find_by_name(global_preferences_globals.current.names[controller_index], NULL, profile_index);
}

// Remembers the name of the game variant chosen last, to be saved with the preferences.
// @retail 0x120e40
void global_preferences_set_game_variant_name(wchar_t const *name)
{
	wcsncpy(global_preferences_globals.current.names[k_preferences_game_variant_name], name, k_preferences_name_length);
	global_preferences_globals.current.names[k_preferences_game_variant_name][k_preferences_name_length] = 0;
	global_preferences_globals.dirty = true;
}

// Remembers the index of the playlist chosen last, unless it is NONE.
// @retail 0x121040
void global_preferences_set_playlist(long playlist_index)
{
	if (playlist_index != NONE)
	{
		global_preferences_globals.current.last_playlist_selection = playlist_index;
		global_preferences_globals.dirty = true;
	}
}

// Remembers the difficulty chosen for the solo campaign, kept between easy and legendary.
// @retail 0x121060
void global_preferences_set_solo_difficulty(long difficulty)
{
	if (difficulty < _game_difficulty_easy)
		global_preferences_globals.current.solo_difficulty = _game_difficulty_easy;
	else
	{
		global_preferences_globals.current.solo_difficulty = _game_difficulty_legendary;
		if (!(difficulty > _game_difficulty_legendary))
			global_preferences_globals.current.solo_difficulty = difficulty;
	}
	global_preferences_globals.dirty = true;
}

// Copies the current solo campaign difficulty to *difficulty, keeping it between easy and legendary.
// @retail 0x1210a0
void global_preferences_get_solo_difficulty(long *difficulty)
{
	*difficulty = global_preferences_globals.current.solo_difficulty < _game_difficulty_easy ? _game_difficulty_easy :
		(global_preferences_globals.current.solo_difficulty > _game_difficulty_legendary ? _game_difficulty_legendary :
			global_preferences_globals.current.solo_difficulty);
}

// Remembers the campaign difficulty chosen in the lobby, kept between easy and legendary.
// @retail 0x1210c0
void global_preferences_set_lobby_difficulty(long difficulty)
{
	if (difficulty < _game_difficulty_easy)
		global_preferences_globals.current.lobby_difficulty = _game_difficulty_easy;
	else
	{
		global_preferences_globals.current.lobby_difficulty = _game_difficulty_legendary;
		if (!(difficulty > _game_difficulty_legendary))
			global_preferences_globals.current.lobby_difficulty = difficulty;
	}
	global_preferences_globals.dirty = true;
}

// Copies the current lobby campaign difficulty to *difficulty, keeping it between easy and legendary.
// @retail 0x121100
void global_preferences_get_lobby_difficulty(long *difficulty)
{
	*difficulty = global_preferences_globals.current.lobby_difficulty < _game_difficulty_easy ? _game_difficulty_easy :
		(global_preferences_globals.current.lobby_difficulty > _game_difficulty_legendary ? _game_difficulty_legendary :
			global_preferences_globals.current.lobby_difficulty);
}

// Signs changed preferences and queues a write of them. Does nothing while an earlier file operation is
// under way. The dirty flag then stays set, and the main loop calls this again on the next frame.
// The saved copy becomes the basis for the next comparison before signing or writing.
// Even if signing fails or the file is unavailable, the dirty flag clears.
// @retail 0x121120
void global_preferences_write_if_changed(void)
{
	if (global_preferences_globals.dirty && global_preferences_globals.done)
	{
		long difference = memory_compare_blocks(PREFERENCES_DATA(&global_preferences_globals.current),
			PREFERENCES_DATA(&global_preferences_globals.saved), k_preferences_data_size);
		if (difference != 0)
		{
			XCALCSIG_SIGNATURE signature;
			bool signed_data;

			memcpy(PREFERENCES_DATA(&global_preferences_globals.saved),
				PREFERENCES_DATA(&global_preferences_globals.current), k_preferences_data_size);
			signed_data = false;
			g_content_signature_handle = XCalculateSignatureBegin(XCALCSIG_FLAG_NON_ROAMABLE);
			if (g_content_signature_handle != INVALID_HANDLE_VALUE &&
				XCalculateSignatureUpdate(g_content_signature_handle,
					(BYTE const *)PREFERENCES_DATA(&global_preferences_globals.saved),
					k_preferences_data_size) == ERROR_SUCCESS)
			{
				signed_data = signature_calculate_end(&signature);
			}
			if (global_preferences_globals.file.handle != INVALID_HANDLE_VALUE && signed_data)
			{
				// Flush the file when the write finishes.
				s_file_write_flags flags(k_async_write_flush_flag);

				global_preferences_globals.saved.signature = signature;
				global_preferences_globals.write_task = async_write_queue_task(global_preferences_globals.file,
					&global_preferences_globals.saved, sizeof(global_preferences_globals.saved), 0, flags,
					_async_category_saved_state, k_preferences_write_priority, NULL, &global_preferences_globals.done);
			}
		}
		global_preferences_globals.dirty = false;
	}
}

// Resets the current settings to their defaults and marks them for saving.
// Clears the saved settings from version onward so that the next comparison finds a difference.
// The saved signature stays unchanged.
// @retail 0x121220
void global_preferences_set_defaults(void)
{
	memset(&global_preferences_globals.current, 0, sizeof(global_preferences_globals.current));
	global_preferences_globals.current.map_cache_language = NONE;
	global_preferences_globals.current.font_cache_language = NONE;
	global_preferences_globals.current.version = k_preferences_version;
	global_preferences_globals.current.map_cache_version = 0;
	global_preferences_globals.current.solo_difficulty = _game_difficulty_normal;
	global_preferences_globals.current.lobby_difficulty = _game_difficulty_normal;
	memset(PREFERENCES_DATA(&global_preferences_globals.saved), 0, k_preferences_data_size);
	global_preferences_globals.dirty = true;
}

// Corrects invalid languages and menu choices and checks both bandwidth sample counts.
// An invalid count clears both sample histories.
// The variant name is terminated in the supplied record, but the four profile names are terminated
// in the current settings.
// @retail 0x121280
void global_preferences_verify(s_global_preferences *preferences)
{
	preferences->names[k_preferences_game_variant_name][k_preferences_name_length] = 0;
	for (long i = 0; i < k_preferences_controller_count; i++)
		global_preferences_globals.current.names[i][k_preferences_name_length] = 0;

	if (preferences->map_cache_language < 0 || preferences->map_cache_language >= k_language_count)
		preferences->map_cache_language = NONE;
	if (preferences->font_cache_language < 0 || preferences->font_cache_language >= k_language_count)
		preferences->font_cache_language = NONE;
	preferences->last_playlist_selection = preferences->last_playlist_selection < 0 ? 0 :
		(preferences->last_playlist_selection > k_last_playlist_index ? k_last_playlist_index :
		preferences->last_playlist_selection);
	preferences->solo_difficulty = preferences->solo_difficulty < _game_difficulty_easy ? _game_difficulty_easy :
		(preferences->solo_difficulty > _game_difficulty_legendary ? _game_difficulty_legendary :
		preferences->solo_difficulty);
	preferences->lobby_difficulty = preferences->lobby_difficulty < _game_difficulty_easy ? _game_difficulty_easy :
		(preferences->lobby_difficulty > _game_difficulty_legendary ? _game_difficulty_legendary :
		preferences->lobby_difficulty);

	// Each array starts with its sample count. A bad count discards both histories.
	if (preferences->probe_samples[0] < 0 || (dword)preferences->probe_samples[0] > k_bandwidth_sample_limit ||
		preferences->session_bandwidth_samples[0] < 0 ||
			(dword)preferences->session_bandwidth_samples[0] > k_bandwidth_sample_limit)
	{
		memset(preferences->probe_samples, 0,
			sizeof(preferences->probe_samples) + sizeof(preferences->session_bandwidth_samples));
	}
}

// Loads the preferences once and keeps a copy of the checked settings to compare later changes with.
// A file that does not open, a short read, a version mismatch or a bad signature restores defaults.
// If the file opens but the record fails a check, the game tries to save the defaults and queues
// a resize to one record.
// @retail 0x121350
void global_preferences_initialize(void)
{
	if (!global_preferences_globals.initialized)
	{
		global_preferences_globals.initialized = true;
		async_open_queue_task(g_global_preferences_path, _async_file_access_read | _async_file_access_write,
			_async_file_open_or_create, _async_file_flag_sequential_access, _async_category_saved_state,
			k_async_priority_waited_for, &global_preferences_globals.file, &global_preferences_globals.done);
		async_wait_until_done(&global_preferences_globals.done, false);
		if (global_preferences_globals.file.handle != INVALID_HANDLE_VALUE)
		{
			s_global_preferences preferences;
			XCALCSIG_SIGNATURE signature;
			dword bytes_read;
			bool valid;

			async_read_queue_task(global_preferences_globals.file, &preferences, sizeof(preferences), 0,
				_async_category_saved_state, k_async_priority_waited_for, &bytes_read, &global_preferences_globals.done);
			async_wait_until_done(&global_preferences_globals.done, false);

			// The console computes its own signature over the settings.
			bool signed_data = false;
			g_content_signature_handle = XCalculateSignatureBegin(XCALCSIG_FLAG_NON_ROAMABLE);
			if (g_content_signature_handle != INVALID_HANDLE_VALUE &&
				XCalculateSignatureUpdate(g_content_signature_handle, (BYTE const *)PREFERENCES_DATA(&preferences),
					k_preferences_data_size) == ERROR_SUCCESS)
			{
				signed_data = signature_calculate_end(&signature);
			}
			valid = true;
			valid &= preferences.version == k_preferences_version;
			valid &= signed_data && memcmp(&signature, &preferences.signature, sizeof(signature)) == 0;
			// The last test reads valid through a reference to match the original's code.
			bool const &version_and_signature_valid = valid;
			valid = version_and_signature_valid & (bytes_read == sizeof(preferences));
			if (valid)
			{
				// The checked settings become the baseline for later changes.
				global_preferences_verify(&preferences);
				global_preferences_globals.done = true;
				global_preferences_globals.current = preferences;
				memcpy(PREFERENCES_DATA(&global_preferences_globals.saved),
					PREFERENCES_DATA(&global_preferences_globals.current), k_preferences_data_size);
				return;
			}
		}
		// The game keeps the defaults even if the file never opens.
		global_preferences_set_defaults();
		if (global_preferences_globals.file.handle != INVALID_HANDLE_VALUE)
		{
			global_preferences_flush();
			global_preferences_globals.write_task = async_resize_queue_task(global_preferences_globals.file,
				sizeof(s_global_preferences), _async_category_saved_state, k_preferences_write_priority, NULL,
				&global_preferences_globals.done);
		}
	}
}
