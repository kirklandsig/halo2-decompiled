/* The console stores cache settings, menu choices and bandwidth samples in z:\preferences.dat.
   The first four names are the profiles of the controllers. The fifth is the last game variant. */
#ifndef SAVED_PREFERENCES_H
#define SAVED_PREFERENCES_H

#include "base_definitions.h"
#include "job_queue.h"
#include <xtl.h>
#include <stddef.h>
#include "layout_checks.h"

enum
{
	k_preferences_controller_count = 4,
	/* The place of the last game variant in s_global_preferences.names, after the profiles of the controllers. */
	k_preferences_game_variant_name = 4,
	k_preferences_name_count = 5,
	k_preferences_name_length = 31
};

struct s_global_preferences
{
	XCALCSIG_SIGNATURE signature;
	long version;
	long map_cache_language;
	long font_cache_language;
	long last_campaign_level;
	byte font_table_time[8];
	wchar_t names[k_preferences_name_count][k_preferences_name_length + 1];
	long last_map_id;
	long last_playlist_selection;
	long solo_difficulty;
	long lobby_difficulty;
	union
	{
		long bandwidth_samples[27];
		struct
		{
			long probe_samples[9];
			long session_bandwidth_samples[18];
		};
	};
	/* A failed tag read clears the saved build number so the next startup resets the map cache. */
	long map_cache_version;
	real decaying_level;
	long decaying_count;
	long last_main_menu_item;
	/* The Xbox Live menu restores the last selection if its index is between 0 and 3. */
	long last_xbox_live_menu_item;
};

CHECK_OFFSET(s_global_preferences, bandwidth_samples, 0x17c);
CHECK_OFFSET(s_global_preferences, decaying_level, 0x1ec);
CHECK_OFFSET(s_global_preferences, decaying_count, 0x1f0);
CHECK_SIZE(s_global_preferences, 0x1fc);

/* The saved copy holds the data for an asynchronous write while the menus edit the current copy. */
struct s_global_preferences_globals
{
	bool initialized;
	/* This flag requests a comparison with the saved copy before writing. */
	bool dirty;
	s_file_handle file;
	s_global_preferences current;
	s_global_preferences saved;
	long write_task;
	bool volatile done;
};

CHECK_OFFSET(s_global_preferences_globals, current, 8);

extern s_global_preferences_globals global_preferences_globals;

/* Looks up the last variant by name and returns its file index. If the lookup fails, the buffer receives
   default Slayer settings and the function returns NONE. */
long __stdcall global_preferences_get_game_variant(byte *buffer);

/* Waits for any pending write before saving newer changes and flushing the file. */
void __fastcall global_preferences_flush(void);

/* Remembers the name of the profile a controller uses, to be saved with the preferences. */
void __fastcall global_preferences_set_profile_name(long index, wchar_t const *name);

/* Finds the saved profile whose name the preferences keep for a controller. */
void __fastcall global_preferences_get_profile_index(long *profile_index, long controller_index);

void __fastcall global_preferences_set_game_variant_name(wchar_t const *name);

/* Remembers the index of the playlist chosen last, unless it is -1. */
void __fastcall global_preferences_set_playlist(long hopper_index);

/* Remembers the difficulty chosen for the solo campaign, kept between easy and legendary. */
void __fastcall global_preferences_set_solo_difficulty(long difficulty);

void __fastcall global_preferences_get_solo_difficulty(long *difficulty);

/* Remembers the campaign difficulty chosen in the lobby, kept between easy and legendary. */
void __fastcall global_preferences_set_lobby_difficulty(long difficulty);

void __fastcall global_preferences_get_lobby_difficulty(long *difficulty);

/* A short read, a version mismatch or a bad signature restores defaults. If the file opened, the game
   tries to save those defaults and queues a resize to one preferences record. */
void __fastcall global_preferences_initialize(void);

#endif
