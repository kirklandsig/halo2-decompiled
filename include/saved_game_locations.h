/* The game keeps signed-in profiles accessible while the file cache is absent. */

#ifndef SAVED_GAME_LOCATIONS_H
#define SAVED_GAME_LOCATIONS_H

struct s_saved_game_file_location;

/* Returns an index for the current cache or NONE. Retained profiles keep their built-in slot or match by type and
   directory. Drops the old reference even on a miss. Without retained locations the generation must match. */
long __fastcall saved_game_refresh_profile_index(long file_index);

/* Marks save memory active at every stage. Only the shared stage allocates a cache. */
void __stdcall saved_game_memory_initialize(long stage);

/* Preserves the locations of signed-in profiles before releasing the file cache and marking memory
   inactive. */
void __fastcall saved_game_memory_dispose(void);

/* Copies the disk location from the cache. Without a cache, requires an exact retained profile index. Returns
   false without changing location on a miss. */
bool __fastcall saved_game_file_get_location(long file_index, void *location);

/* Returns true only for an update to the active cache. Updates to retained profiles return false. While locked,
   only a different thread updating the locked file can write. */
bool __fastcall saved_game_file_set_location(long file_index, s_saved_game_file_location *location);

#endif
