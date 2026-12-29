// @flags /O2 /Oi /Gr
/* At startup the game opens six slots for maps on the hard disk. A change of language or cache
   version invalidates every map left over from the previous run. */

#include "base_definitions.h"
#include "language.h"
#include "saved_preferences.h"
#include <string.h>
#include "cache_copy_globals.h"
#include "map_cache_startup.h"
#include "cache_file_cleanup.h"
#include "cache_file_reads.h"

#include "cache_file_record.h"
#include "cache_file_table.h"
#include "cache_file_slots.h"
#include "globals.h"

/* Updates a saved cache preference and deletes all cached maps if the value changes.
   A change also marks the preferences for saving. Each preference is checked separately,
   so changing both causes two passes over the six files. */
static inline void preference_update(long *field, long value)
{
	if (*field != value)
	{
		cache_files_delete_range(0, k_cache_file_slot_count);
		*field = value;
		global_preferences_globals.dirty = true;
	}
}

/* Resets the map cache and opens its six files. Clears the slot table and the copy state
   before opening the files. The cache version is the game build number. When a map loads,
   cache_files_load_map sets the saved version to zero after a failed tag read or an invalid
   tag index, so the next startup clears the cache. */
// @retail 0x2136c0
void cache_files_reset_and_open(void)
{
	memset(&g_cache_file_table, 0, sizeof(g_cache_file_table));
	memset(&g_cache_copy_globals, 0, sizeof(g_cache_copy_globals));
	g_cache_file_table.current = NONE;
	g_cache_copy_globals.done = true;
	g_cache_copy_globals.task = NONE;
	g_cache_copy_globals.slot = NONE;
	preference_update(&global_preferences_globals.current.map_cache_language, get_current_language());
	preference_update(&global_preferences_globals.current.map_cache_version, k_game_build_number);
	cache_files_open_slots();
}
