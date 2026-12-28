// @flags /O2 /Gr /GL-
/* Waits for a map to be copied from the disc to the hard disk before the game loads it.
   The copy borrows its buffer from the texture cache. No map is loaded while the loading screen runs,
   so the wait starts a temporary heap with a texture cache. The game releases that heap before loading the map. */

#include "base_definitions.h"
#include "physical_memory_stages.h"
#include "main_map_copy_wait.h"
#include "main_map_resources.h"
#include "texture_cache_bitmaps.h"
#include "loading.h"

// Waits for the map to reach the disk cache and returns true when it is cached.
// The loading screen and network stay active during the wait. The result is false
// once three failed copies are on record for this map.
// @retail 0x18f100
bool __stdcall main_wait_for_map_copy(char const *map_name)
{
	physical_memory_begin_nested_heap();
	texture_cache_initialize_for_new_map();
	g_main_map_state = _main_map_texture_cache_only;
	bool result = map_copy_request_by_mode(map_name, _map_request_wait_required);
	texture_cache_dispose_from_old_map();
	g_physical_memory_stages.heap_depth--;
	g_main_map_state = _main_map_no_heap;
	return result;
}
