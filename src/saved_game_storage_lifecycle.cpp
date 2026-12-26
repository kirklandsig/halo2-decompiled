// @flags /O2 /Gr
/* Map unload clears the string list for save labels, and the main menu sets it when supplied and rebuilds
   the built-in file list starting with the default profile. Shutdown checks the storage idle flag before
   dropping the file cache. */

#include "base_definitions.h"
#include "saved_game_storage.h"
#include "saved_game_storage_lifecycle.h"
#include "saved_game_catalog.h"
#include "saved_game_locations.h"
#include "async.h"

// Entry 9 of g_game_subsystem_callback_table drops the map string list on unload.
// @retail 0x215720
void saved_game_on_map_unload(void)
{
	g_saved_game_storage_globals.type_names_index = NONE;
}

// Sets the type name string list if supplied and resets the built-in files to the default profile.
// @retail 0x2157c0
void saved_game_initialize_for_menu(long saved_game_type_strings)
{
	if (saved_game_type_strings != NONE)
		g_saved_game_storage_globals.type_names_index = saved_game_type_strings;
	if (g_saved_game_storage_cache)
	{
		((s_saved_game_storage_cache *)g_saved_game_storage_cache)->builtin_file_count = 0;
		saved_game_add_default_profile();
	}
}

#include <xtl.h>

void sound_system_update_while_waiting(void);

// Shuts down saved game storage and drops the file cache after pending storage work finishes.
// Cache disposal also retains the locations of signed-in profiles.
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
