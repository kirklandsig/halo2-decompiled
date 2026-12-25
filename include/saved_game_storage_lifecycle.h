/* Map changes replace the string list for saved game labels. */

#ifndef SAVED_GAME_STORAGE_LIFECYCLE_H
#define SAVED_GAME_STORAGE_LIFECYCLE_H

/* Entry 9 of g_game_subsystem_callback_table drops the map string list on unload. */
void saved_game_on_map_unload(void);

/* Sets the type name string list if supplied and resets the built-in files to the default profile. */
void __fastcall saved_game_initialize_for_menu(long saved_game_type_strings);

/* Waits for pending storage work, resets the subsystem flags and releases the saved game cache. */
void saved_game_storage_dispose(void);

#endif
