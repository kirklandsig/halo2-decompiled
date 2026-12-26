/* The six cache files on the hard disk that maps are copied to. */

#ifndef CACHE_FILE_SLOTS_H
#define CACHE_FILE_SLOTS_H

#include "base_definitions.h"

struct s_cache_file;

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

/* Returns the slot of an e_map_dependency, or NONE. */
long __fastcall cache_file_slot_from_type(long dependency);

/* Returns the cache file of an e_map_dependency, or NULL. */
s_cache_file *__fastcall cache_file_from_type(long dependency);

/* Returns the slot capacity in bytes, or zero for an unknown slot. */
long __fastcall cache_file_size_limit(long index);

/* Writes the path of the file of a slot. The shared maps are on drive z, the others on drive n. */
void __fastcall cache_file_path_from_slot(long index, char *path, long path_size);

/* Reads the map header of a slot's file and waits for it. Returns false if the header is not valid. */
bool __fastcall cache_file_header_read(long index);

/* Chooses the slot that a new map of an e_map_type is copied to, or NONE. */
long __fastcall cache_file_choose_slot(short map_type, dword map_size);

extern char const *g_map_slot_suffix;

#endif
