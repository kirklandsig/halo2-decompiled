/* The six cache files on the hard disk that maps are copied to. */

#ifndef CACHE_FILE_SLOTS_H
#define CACHE_FILE_SLOTS_H

#include "base_definitions.h"

/* Which map each slot is for (g_cache_file_table.files). */
enum e_cache_file_slot
{
	_cache_file_slot_shared,
	_cache_file_slot_campaign_shared,
	_cache_file_slot_main_menu,
	_cache_file_slot_multiplayer,
	_cache_file_slot_campaign_0,
	_cache_file_slot_campaign_1,

	k_cache_file_slot_count
};

/* The maps that other maps depend on. */
enum e_map_dependency
{
	_map_dependency_main_menu,
	_map_dependency_shared,
	_map_dependency_campaign_shared,

	k_map_dependency_count
};

struct s_cache_file;

extern char const *g_map_slot_suffix;

/* Returns the slot of an e_map_dependency, or NONE. */
long __fastcall cache_file_slot_from_type(long dependency);

/* Returns the cache file of an e_map_dependency, or NULL. */
s_cache_file *__fastcall cache_file_from_type(long dependency);

/* Returns the slot capacity in bytes, or zero for an unknown slot. */
long __fastcall cache_file_size_limit(long slot_index);

/* Writes the path of a slot's file, or an empty path for an unknown slot. Both shared maps are on drive z, the
   others on drive n. path_size is the size of the buffer in bytes and must be positive. */
void __fastcall cache_file_path_from_slot(long slot_index, char *path, long path_size);

/* Queues a read of the map header from the slot's open file into its record in g_cache_file_table.
   Waits for the read and returns true only if the whole header arrives and passes cache_header_verify. */
bool __fastcall cache_file_header_read(long slot_index);

/* Chooses the slot that a new map of an e_map_type is copied to. It must have room for map_size bytes and not hold
   the current map. Returns NONE if there is no such slot.
   Of the two campaign slots it takes the one with the earlier copy_time, which is zero for an empty slot, and the
   first on a tie. A copy_time in the future, which a wrong clock can leave, comes before any past one, and the first
   slot wins if both have one. */
long __fastcall cache_file_choose_slot(short map_type, dword map_size);

#endif
