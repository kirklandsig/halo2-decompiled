/* The game keeps signed-in profiles accessible while the file cache is absent. */

#ifndef SAVED_GAME_LOCATIONS_H
#define SAVED_GAME_LOCATIONS_H

struct s_saved_game_file_location;

/* After cache disposal, built-in profiles keep their slot and disk profiles must match by type and
   directory. */
long __fastcall saved_game_refresh_profile_index(long file_index);

/* Marks saved game memory active and allocates the file cache for the first memory stage. */
void __stdcall saved_game_memory_initialize(long stage);

/* Preserves the locations of signed-in profiles before releasing the file cache and marking memory
   inactive. */
void __fastcall saved_game_memory_dispose(void);

/* The cache supplies locations only for files on disk. Without it, the lookup uses the retained profile
   list and requires an exact file index match. */
bool __fastcall saved_game_file_get_location(long file_index, void *location);

/* While a file is locked, only a different thread can update its location, and other files are blocked.
   Updating a retained location leaves the return value false. */
bool __fastcall saved_game_file_set_location(long file_index, s_saved_game_file_location *location);

#endif
