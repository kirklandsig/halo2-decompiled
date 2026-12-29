/* The console saves menu choices, profile and variant names, cache settings, the betrayal score and boot count, and
   bandwidth estimates in z:\preferences.dat. */

#ifndef SAVED_PREFERENCES_H
#define SAVED_PREFERENCES_H

#include "base_definitions.h"
#include "job_queue.h"
#include <xtl.h>
#include "transport_and_bandwidth.h"
#include "layout_checks.h"

enum
{
	k_preferences_controller_count = 4,
	/* The variant name follows the controller profiles. */
	k_preferences_game_variant_name = k_preferences_controller_count,
	k_preferences_name_count = k_preferences_game_variant_name + 1,
	k_preferences_name_length = 31
};

/* One record on disk. The console signs everything from version to the end. */
struct s_global_preferences
{
	XCALCSIG_SIGNATURE signature;
	long version;
	long map_cache_language;  /* NONE for an unrecognized or unset language in either cache */
	long font_cache_language;
	long last_campaign_level;  /* map ID, or NONE to use the default level */
	byte font_table_time[sizeof(FILETIME)];  /* time of the cached font table */
	wchar_t names[k_preferences_name_count][k_preferences_name_length + 1];
	long last_map_id;  /* last map accepted by the lobby, including campaign maps. NONE for no selection. */
	long last_playlist_selection;  /* clamped to 0 through 15 on load */
	long solo_difficulty;
	long lobby_difficulty;
	/* Both lists start with a count. Rates are in bits per second. The session list holds peak and
	   smoothed rates followed by the count of faster probes. */
	union
	{
		long bandwidth_samples[k_bandwidth_sample_slot_count];
		struct
		{
			long probe_samples[k_measurement_count_slot];
			long session_bandwidth_samples[k_bandwidth_sample_slot_count - k_measurement_count_slot];
		};
	};
	/* Game build number that the map cache belongs to. If it differs at startup, the game deletes all cached maps.
	   A failed tag read sets it to zero to force this on the next startup. */
	long map_cache_version;
	/* Local players share both, and both fall over time (player_betrayal_limits.cpp). */
	real betrayal_score;  /* score for teammate kills and assists, reduced over time (player_betrayal_limits.cpp) */
	long betrayal_boot_count;  /* their requests to boot a betrayer, reduced over time */
	long last_main_menu_item;  /* The main menu restores indices 0 through 4. */
	/* The Xbox Live menu restores the last selection if its index is between 0 and 3. */
	long last_xbox_live_menu_item;
};
CHECK_OFFSET(s_global_preferences, bandwidth_samples, 0x17c);
CHECK_OFFSET(s_global_preferences, betrayal_score, 0x1ec);
CHECK_OFFSET(s_global_preferences, betrayal_boot_count, 0x1f0);
CHECK_SIZE(s_global_preferences, 0x1fc);

/* The menus edit current. The game copies changes to saved before signing and queuing a write.
   The next comparison uses saved even if signing failed or the file was unavailable. */
struct s_global_preferences_globals
{
	bool initialized;
	/* This flag requests a comparison with the saved copy before writing. */
	bool dirty;
	s_file_handle file;
	s_global_preferences current;
	s_global_preferences saved;
	long write_task;  /* task ID of the last queued write or resize */
	bool volatile done;  /* completion flag shared by opens, reads, writes and resizes */
};
CHECK_OFFSET(s_global_preferences_globals, current, 8);

extern s_global_preferences_globals global_preferences_globals;

/* Loads preferences once and checks the saved values. A missing file, failure to open the file, short read,
   wrong version or bad signature restores defaults. If the file opens but the record fails a check,
   the game tries to save the defaults and queues a resize to one record. */
void __fastcall global_preferences_initialize(void);

/* Saves changed preferences and flushes the file. If the file is open, it waits for pending writes
   before saving and waits for the new write before flushing. Otherwise it does nothing. */
void __fastcall global_preferences_flush(void);

/* Remembers the profile name for controller 0 through 3 and marks the preferences dirty.
   Keeps up to 31 wide characters. */
void __fastcall global_preferences_set_profile_name(long controller_index, wchar_t const *name);

/* Looks up the controller's profile by name on disk and among built-ins. Writes NONE if there is no match. */
void __fastcall global_preferences_get_profile_index(long *profile_index, long controller_index);

/* Remembers the name of the last selected game variant and marks the preferences dirty.
   Keeps up to 31 wide characters. */
void __fastcall global_preferences_set_game_variant_name(wchar_t const *name);

struct s_game_variant;

/* Loads the last variant by name and returns its file index. An empty name or failed lookup gives
   Slayer defaults and returns NONE. */
long __stdcall global_preferences_get_game_variant(s_game_variant *variant);

/* Remembers the selected playlist unless its index is NONE. */
void __fastcall global_preferences_set_playlist(long playlist_index);

/* Remembers the difficulty chosen for the solo campaign, kept between easy and legendary. */
void __fastcall global_preferences_set_solo_difficulty(long difficulty);

/* Copies the current solo campaign difficulty to *difficulty, clamped to easy through legendary. */
void __fastcall global_preferences_get_solo_difficulty(long *difficulty);

/* Remembers the campaign difficulty chosen in the lobby, kept between easy and legendary. */
void __fastcall global_preferences_set_lobby_difficulty(long difficulty);

/* Copies the current lobby campaign difficulty to *difficulty, clamped to easy through legendary. */
void __fastcall global_preferences_get_lobby_difficulty(long *difficulty);

#endif
