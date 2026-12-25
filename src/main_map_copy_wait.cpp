// @flags /O2 /Gr /GL-
/* The map copy borrows its buffer from a temporary texture cache while the loading
   screen runs. The game releases that heap before loading the map. */

#include "base_definitions.h"
#include "physical_memory_stages.h"
#include "main_map_copy_wait.h"
#include "main_map_resources.h"
#include "texture_cache_bitmaps.h"
#include "loading.h"

enum
{
	_main_map_no_heap = 0,
	_main_map_texture_cache_only = 5,
	_map_request_wait_required = 2
};

// Keeps the loading screen and network active until the map is available on the
// utility drive. Three failed copy attempts make the request return false.
// @retail 0x18f100
bool __stdcall main_wait_for_map_copy(char const *map_name)
{
	physical_memory_begin_nested_heap();
	texture_cache_initialize_for_new_map();
	g_main_map_state = _main_map_texture_cache_only;
	bool result = map_request_and_wait(map_name, _map_request_wait_required);
	texture_cache_dispose_from_old_map();
	g_physical_memory_stages.heap_depth--;
	g_main_map_state = _main_map_no_heap;
	return result;
}
