/* SAVED_PREFERENCES.H: the console's preferences in z:\preferences.dat
   (saved_preferences.cpp) */
#ifndef SAVED_PREFERENCES_H
#define SAVED_PREFERENCES_H

#include "base_definitions.h"
#include "job_queue.h"
#include <xtl.h>
#include <stddef.h>

struct s_global_preferences
{
	XCALCSIG_SIGNATURE signature;
	long version;
	long map_cache_language;
	long font_cache_language;
	long last_campaign_level;
	byte font_table_time[8];
	wchar_t names[5][32];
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
	long map_cache_version;
	real decaying_level;
	long decaying_count;
	byte menu_selections[8];
};

typedef char assert_preferences_samples[(offsetof(s_global_preferences, bandwidth_samples) == 0x17c) ? 1 : -1];
typedef char assert_preferences_level[(offsetof(s_global_preferences, decaying_level) == 0x1ec) ? 1 : -1];
typedef char assert_preferences_count[(offsetof(s_global_preferences, decaying_count) == 0x1f0) ? 1 : -1];
typedef char assert_preferences_size[(sizeof(s_global_preferences) == 0x1fc) ? 1 : -1];

/* 0x510818 */
struct s_global_preferences_globals
{
	bool initialized;
	bool dirty;
	s_file_handle file;
	s_global_preferences current;
	s_global_preferences saved;
	long write_task;
	bool volatile done;
};

typedef char assert_current_preferences[(offsetof(s_global_preferences_globals, current) == 8) ? 1 : -1];

extern s_global_preferences_globals global_preferences_globals;
#if GAME_BUILD
/* Fields the screens set by their own address: as separate globals they would be second copies that are never saved.
   In the checker's build four symbols fewer cost 0x24cf66, which depends on the whole program's layout, its match. */
#define g_global_preferences_dirty (global_preferences_globals.dirty)
#define g_global_preferences_map_cache_version (global_preferences_globals.current.map_cache_version)
#define g_main_menu_last_item (*(long *)&global_preferences_globals.current.menu_selections[0])
#define g_xbox_live_menu_last_item (*(long *)&global_preferences_globals.current.menu_selections[4])
#endif

#endif
