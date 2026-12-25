// The save cache holds built-in files and the directory entries used to look up stored saves.

#include "base_definitions.h"
#include "loop_allocator.h"
#include "saved_game_storage.h"
#include <new>
#include "saved_game_cache_allocation.h"
#include "record_pool.h"

// @flags /O2 /Gr

class c_location_record : public s_saved_game_file_location
{
public:
	c_location_record();
};

struct s_location_storage_table
{
	__forceinline s_location_storage_table() : count(0) {}
	long count;
	c_location_record entries[0x1000];
};

struct s_location_storage
{
	__forceinline s_location_storage() : count(0) {}
	long count;
	byte unknown004[0xbef8 - 4];
	/* The memory unit selects a table. This build has one table. */
	// The array is written this way to match the original's code.
	s_location_storage_table locations[1];
	long generation;
	byte unknown4bf00[0x6bf00 - 0x4bf00];
};

// The cache takes the current generation before the counter advances. It wraps after 512 generations.
// @retail 0x215880
void saved_game_cache_allocate(void *reference)
{
	void *buffer = ((c_memory_source *)reference)->allocate(sizeof(s_location_storage));
	s_location_storage *storage = buffer ? new (buffer) s_location_storage : NULL;
	storage->generation = g_saved_game_storage_globals.next_cache_generation;
	g_saved_game_storage_cache = storage;
	g_saved_game_storage_globals.next_cache_generation = (g_saved_game_storage_globals.next_cache_generation + 1) % 512;
	g_saved_game_storage_globals.refresh_flags = 3;
}
