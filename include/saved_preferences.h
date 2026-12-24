/* The console stores cache settings, menu choices and bandwidth samples in z:\preferences.dat.
   The first four names belong to controllers. The fifth identifies the last game variant. */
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
	/* Holds the version of the maps copied to the hard disk; cleared so that they are copied anew after a failure */
	long map_cache_version;
	real decaying_level;
	long decaying_count;
	long last_main_menu_item;
	/* Holds the item chosen last in the Xbox Live menu, which is selected when the screen opens */
	long last_xbox_live_menu_item;
};

typedef char assert_preferences_samples[(offsetof(s_global_preferences, bandwidth_samples) == 0x17c) ? 1 : -1];
typedef char assert_preferences_level[(offsetof(s_global_preferences, decaying_level) == 0x1ec) ? 1 : -1];
typedef char assert_preferences_count[(offsetof(s_global_preferences, decaying_count) == 0x1f0) ? 1 : -1];
typedef char assert_preferences_size[(sizeof(s_global_preferences) == 0x1fc) ? 1 : -1];

/* The saved copy holds the data for an asynchronous write while the menus edit the current copy. */
struct s_global_preferences_globals
{
	bool initialized;
	/* Set when the console preferences have changed and must be written to disk */
	bool dirty;
	s_file_handle file;
	s_global_preferences current;
	s_global_preferences saved;
	long write_task;
	bool volatile done;
};

typedef char assert_current_preferences[(offsetof(s_global_preferences_globals, current) == 8) ? 1 : -1];

extern s_global_preferences_globals global_preferences_globals;


#endif
