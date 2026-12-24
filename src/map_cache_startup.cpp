// @flags /O2 /Oi /Gr
#include "base_definitions.h"
#include "language.h"
#include "saved_preferences.h"
#include <string.h>
#include "cache_copy_globals.h"

struct s_cache_file
{
    HANDLE handle;
    byte unknown04[0x800];
};

#include "cache_file_table.h"

void __stdcall cache_files_delete_range(long arg_0, long arg_1);
void cache_files_open_slots(void);

/* stores a preference that has changed, after telling the cache files */
static inline void preference_update(long *field, long value)
{
    if (*field != value)
    {
        cache_files_delete_range(0, 6);
        *field = value;
        global_preferences_globals.dirty = true;
    }
}

/* resets the cache files' table and the cache-copy state, then brings the stored language and version up to date.
   Retail clears each of the two objects with one memset (0x385c bytes at g_cache_file_table, 0xb40 at
   g_cache_copy_globals), reads the cached language again after filling it, and compares each preference with
   its new value before saving that value across the call, which is what one update helper taking the value
   gives. */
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
    preference_update(&global_preferences_globals.current.map_cache_version, 0x2651);
    cache_files_open_slots();
}
