/* What saved game storage does when a map unloads, when the main menu starts and when the game shuts down.
   Map unload drops the reference to the string list that determines which save types get labels.
   The label text comes from saved_game_storage.cpp. The main menu supplies a new list and resets
   the list of built-in saves to the default profile. Shutdown releases the file cache.
   Startup is saved_game_storage_initialize in saved_game_storage.h. */

#ifndef SAVED_GAME_STORAGE_LIFECYCLE_H
#define SAVED_GAME_STORAGE_LIFECYCLE_H

/* Drops the map's string list for save types. */
void saved_game_on_map_unload(void);

/* Sets the menu's save type labels and resets the built-in list to the default profile when a cache exists.
   A string list of NONE leaves the current labels in place. */
void __fastcall saved_game_initialize_for_menu(long saved_game_type_strings);

/* Shuts down saved game storage and always disposes of save memory. If storage is initialized, it first
   waits for is_idle, clears both initialization flags and drops the type name string list. */
void saved_game_storage_dispose(void);

#endif
