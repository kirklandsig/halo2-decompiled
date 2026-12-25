/* The six cache files on the hard disk that maps are copied to: slot 0 holds the shared map, 1 the
   campaign shared map, 2 the main menu, 3 a multiplayer map, and 4 and 5 campaign maps. */

#ifndef CACHE_FILE_SLOTS_H
#define CACHE_FILE_SLOTS_H

#include "base_definitions.h"

struct s_cache_file;

/* Returns the slot of a map that other maps depend on, or NONE: type 0 is the main menu, 1 the shared map
   and 2 the campaign shared map. These are not the types of cache_file_choose_slot. */
long __fastcall cache_file_slot_from_type(long type);

/* Returns the cache file of a map that other maps depend on, or NULL. */
s_cache_file *__fastcall cache_file_from_type(long type);

/* Returns the slot capacity in bytes, or zero for an unknown slot. */
long __fastcall cache_file_size_limit(long index);

/* Writes the path of the file of a slot. Slots 0 and 1 are on drive z, the others on drive n. */
void __fastcall cache_file_path_from_slot(long index, char *path, long path_size);

/* Reads the map header of a slot's file and waits for it. Returns false if the header is not valid. */
bool __fastcall cache_file_header_read(long index);

/* Chooses the slot that a new map is copied to, or NONE. */
long __fastcall cache_file_choose_slot(short type, dword size);

extern char const *g_map_slot_suffix;

#endif
