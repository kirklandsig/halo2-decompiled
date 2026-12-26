// @flags /O2 /Gr
// The save cache holds built-in files and the directory entries used to look up stored saves.

#include "base_definitions.h"
#include "loop_allocator.h"
#include "saved_game_storage.h"
#include <stddef.h>
#include <new>
#include "saved_game_cache_allocation.h"

enum { k_saved_game_device_count = 1 };

// The constructor in saved_game_catalog.cpp clears the directory and display names.
class c_location_record : public s_saved_game_file_location
{
public:
	c_location_record();
};

struct s_location_storage_table
{
	__forceinline s_location_storage_table() : count(0)
	{
	}

	long count;
	c_location_record entries[k_saved_game_location_count];
};

// This view of s_saved_game_storage_cache runs a constructor for each location.
struct s_location_storage
{
	__forceinline s_location_storage() : builtin_file_count(0)
	{
	}

	long builtin_file_count;
	s_saved_game_builtin_file builtin_files[k_saved_game_builtin_file_count];
	// The original compiler needs the array here. Its only table belongs to the hard disk.
	s_location_storage_table locations[k_saved_game_device_count];
	long generation;
	byte copy_buffer[k_saved_game_copy_chunk_size];
};
CHECK_SIZE(s_location_storage, sizeof(s_saved_game_storage_cache));
CHECK_OFFSET(s_location_storage, generation, offsetof(s_saved_game_storage_cache, generation));

// File indices carry the cache generation so a later cache can reject stale indices.
// @retail 0x215880
void saved_game_cache_allocate(void *memory_source)
{
	void *buffer = ((c_memory_source *)memory_source)->allocate(sizeof(s_location_storage));
	s_location_storage *storage = buffer ? new (buffer) s_location_storage : NULL;
	storage->generation = g_saved_game_storage_globals.next_cache_generation;
	g_saved_game_storage_cache = storage;
	g_saved_game_storage_globals.next_cache_generation =
		(g_saved_game_storage_globals.next_cache_generation + 1) % k_saved_game_cache_generation_count;
	g_saved_game_storage_globals.refresh_flags = k_saved_game_refresh_all_flags;
}
