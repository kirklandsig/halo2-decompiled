// @flags /O2 /Gr
/* What saved game storage does when a map unloads, when the main menu starts and when the game shuts down. The
   menu supplies the string list that determines which save names get a type label. The label text comes
   from saved_game_storage.cpp. The menu rebuilds the built-in file list starting with the default profile.
   Map unload drops the reference to the string list. Shutdown waits until storage is idle
   before it drops the file cache. The start is saved_game_storage_initialize in saved_game_storage.cpp. */

#include "base_definitions.h"
#include "saved_game_storage.h"
#include "saved_game_storage_lifecycle.h"
#include "saved_game_catalog.h"
#include "saved_game_locations.h"
#include "async.h"

// Drops the reference to the map's string list. Without it, save names omit the type label.
// Entry 9 of g_game_subsystem_callback_table calls this.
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
