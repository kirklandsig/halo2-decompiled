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

/* Supply a positive path_size in bytes including the terminator. Both shared maps use drive z and other slots
   use drive n. An unknown slot gives an empty path. */
void __fastcall cache_file_path_from_slot(long slot_index, char *path, long path_size);

/* Reads the map header of a slot's file and waits for it. Returns false if the header is not valid. */
bool __fastcall cache_file_header_read(long slot_index);

/* Pass a valid e_map_type. Chooses a slot of that type with room for map_size bytes, excluding
   the current map. Returns NONE if none qualifies. Of two eligible campaign slots, replace the
   one with the earlier last_used time, preferring a future timestamp over either past time. */
long __fastcall cache_file_choose_slot(short map_type, dword map_size);

#endif
