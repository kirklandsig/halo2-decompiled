// @flags /O2 /Gr /GL-
/* The map copy borrows its buffer from a temporary texture cache while the loading
   screen runs. The game releases that heap before loading the map. */

#include "base_definitions.h"
#include "physical_memory_stages.h"

extern long g_main_map_state;
void texture_cache_initialize_for_new_map(void);
void texture_cache_dispose_from_old_map(void);
bool __stdcall map_request_and_wait(char const *map_name, long mode);

// Mode 2 keeps the loading screen and network active until the map is available
// on the utility drive. Three failed copy attempts make the request return false.
// @retail 0x18f100
bool __stdcall main_wait_for_map_copy(char const *map_name)
{
	physical_memory_begin_nested_heap();
	texture_cache_initialize_for_new_map();
	g_main_map_state = 5;
	bool result = map_request_and_wait(map_name, 2);
	texture_cache_dispose_from_old_map();
	g_physical_memory_stages.heap_depth--;
	g_main_map_state = 0;
	return result;
}
