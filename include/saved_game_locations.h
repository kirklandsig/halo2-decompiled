/* Looks up and updates save locations by file index and sets up and releases the file cache that holds them.
   A retained list keeps signed-in profiles accessible while the cache is absent. */

#ifndef SAVED_GAME_LOCATIONS_H
#define SAVED_GAME_LOCATIONS_H

struct s_saved_game_file_location;

/* Returns the current file index of a profile whose index is from an earlier cache, or NONE if it is gone. The
   new cache must exist. A built-in profile keeps its slot. A disk profile matches by type and directory and
   must have an entry in the retained list, or the search follows a null pointer. Replaces the entry's old index
   on success and drops the entry on a miss. Without retained locations the generation must match. */
long __fastcall saved_game_refresh_profile_index(long file_index);

/* Marks save memory active at every stage. Only the shared stage allocates a cache. */
void __stdcall saved_game_memory_initialize(long stage);

/* Preserves the locations of signed-in profiles before releasing the file cache and marking memory
   inactive. */
void __fastcall saved_game_memory_dispose(void);

/* Copies the file's s_saved_game_file_location into location and returns true. The cache lookup uses the device
   and slot, skips built-ins and ignores the generation. Without a cache, requires an exact retained index.
   Returns false without changing location on a miss. */
bool __fastcall saved_game_file_get_location(long file_index, s_saved_game_file_location *location);

/* Updates a file's location. Returns true only for an update to the active cache. Updates to retained profiles
   return false. While a rename holds the lock, only the locked file can be updated, and only by a thread other
   than the one that took the lock. */
bool __fastcall saved_game_file_set_location(long file_index, s_saved_game_file_location *location);

#endif
