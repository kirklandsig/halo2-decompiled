/* Looks up and updates save locations by file index and sets up and releases the file cache that holds them.
   A retained list keeps signed-in profiles accessible while the cache is absent. */

#ifndef SAVED_GAME_LOCATIONS_H
#define SAVED_GAME_LOCATIONS_H

struct s_saved_game_file_location;

/* Returns the current file index of a profile, or NONE if the old index cannot be matched to the current cache.
   The new cache must exist. A built-in profile keeps its slot. With retained locations, a disk profile matches
   by type and directory. It must have a retained entry or the search follows a null pointer. A match replaces
   the old index in the list. A miss drops the entry. Each new cache gets a generation number.
   Without retained locations the generation in the old index must match that of the current cache. */
long __fastcall saved_game_refresh_profile_index(long file_index);

/* Marks save memory active at every stage. Only _game_memory_stage_shared allocates a cache.
   The menus, multiplayer and distributed campaigns use this stage. In a distributed campaign,
   the host decides what happens and the other consoles predict it. */
void __stdcall saved_game_memory_initialize(long stage);

/* Preserves the locations of signed-in profiles before releasing the file cache and marking memory
   inactive. */
void __fastcall saved_game_memory_dispose(void);

/* Returns true if it finds a matching entry and copies its location into location.
   The cache lookup uses the device and slot, skips built-ins and ignores the generation.
   Without a cache, the index must match a retained entry exactly. A built-in profile can match
   even though the game saves no location for it. The function then returns true and copies whatever the
   entry last held. A miss returns false and leaves location unchanged. */
bool __fastcall saved_game_file_get_location(long file_index, s_saved_game_file_location *location);

/* Updates a file's location and returns true only for an update to the active cache.
   Updates to retained profiles return false. While a rename holds the lock, only the locked file can be
   updated, and only by a thread other than the one that took the lock. */
bool __fastcall saved_game_file_set_location(long file_index, s_saved_game_file_location *location);

#endif
