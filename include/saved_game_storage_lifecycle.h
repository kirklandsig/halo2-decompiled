/* The menu rebuilds the list of built-in saves. Map changes replace the labels for save types and shutdown
   releases the file cache. */

#ifndef SAVED_GAME_STORAGE_LIFECYCLE_H
#define SAVED_GAME_STORAGE_LIFECYCLE_H

/* Drops the map's string list for save types. */
void saved_game_on_map_unload(void);

/* Keeps the current string list if given NONE. Resets the built-in list to the default profile when a cache
   exists. */
void __fastcall saved_game_initialize_for_menu(long saved_game_type_strings);

/* If initialized, waits for is_idle, clears both initialization flags and drops the type name string list.
   Always disposes of save memory. */
void saved_game_storage_dispose(void);

#endif
