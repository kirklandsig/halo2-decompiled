// @flags /O2 /Gr
/* SAVED_GAME_STORAGE_LIFECYCLE.CPP: a lifecycle callback (entry 9, field_10_2) */

#include "base_definitions.h"
#include "saved_game_storage.h"

void saved_game_add_default_profile(void);

// Clears the reference to the map string list used for saved game type names.
// @retail 0x215720
void saved_game_on_map_unload(void)
{
	g_saved_game_storage_globals.type_names_index = NONE;
}

// Sets the type name string list if supplied and resets the built-in files to the default profile.
// @retail 0x2157c0
void saved_game_initialize_for_menu(long selection)
{
	if (selection != NONE)
		g_saved_game_storage_globals.type_names_index = selection;
	if (g_saved_game_storage_cache)
	{
		*(long *)g_saved_game_storage_cache = 0;
		saved_game_add_default_profile();
	}
}


#include <xtl.h>

void sound_system_update_while_waiting(void);
void saved_game_memory_dispose(void);
void async_wait_until_done(bool volatile *done, bool idle);

// Waits for pending storage work, resets the subsystem flags and releases the saved game cache.
// @retail 0x215730
void saved_game_storage_dispose(void)
{
    if (g_saved_game_storage_globals.is_initialized)
    {
        async_wait_until_done(&g_saved_game_storage_globals.is_idle, true);
        memset(&g_saved_game_storage_initialization, 0, sizeof(g_saved_game_storage_initialization));
        g_saved_game_storage_globals.is_initialized = false;
        g_saved_game_storage_globals.type_names_index = NONE;
    }
    saved_game_memory_dispose();
}
