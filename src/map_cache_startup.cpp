// @flags /O2 /Oi /Gr
/* At startup the game opens six slots for maps on the hard disk. A change of language or cache
   version invalidates every map left over from the previous run. */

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

void __stdcall cache_files_delete_range(long first, long last);
void cache_files_open_slots(void);

/* Each preference is checked separately, so changing both causes two passes over the six files. */
static inline void preference_update(long *field, long value)
{
    if (*field != value)
    {
        cache_files_delete_range(0, 6);
        *field = value;
        global_preferences_globals.dirty = true;
    }
}

/* Startup clears the slot table (0x385c bytes) and copy state (0xb40 bytes) before opening the files.
   The cache version is the game build number (0x2651). A failed tag read sets the saved version
   to zero so the next startup clears the cache. */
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
