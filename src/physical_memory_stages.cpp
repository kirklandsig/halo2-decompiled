// @flags /O2 /Gr
/* Sets up the game's physical memory, the range from 0x61000 to 0x3145000 (about 49 MB), and the stack of
   stages that share it out (physical_memory_stages.h). */

#include "base_definitions.h"
#include "physical_memory_stages.h"
#include <xtl.h>
#include <string.h>

#define k_physical_memory_base_address 0x61000
#define k_physical_memory_limit 0x3145000

// Reserves the whole range and starts the first stage with all of it free. The result of the reservation is
// not checked.
// @retail 0x12b400
void physical_memory_reserve_game_range(void)
{
	memset(&g_physical_memory_stages, 0, sizeof(g_physical_memory_stages));
	g_physical_memory_stages.heap_depth = 0;
	g_physical_memory_stages.base_address = k_physical_memory_base_address;
	g_physical_memory_stages.memory_limit = k_physical_memory_limit;
	g_physical_memory_stages.stage_bottoms[0] = k_physical_memory_base_address;
	g_physical_memory_stages.stage_tops[0] = k_physical_memory_limit;
	XPhysicalAlloc(k_physical_memory_limit - k_physical_memory_base_address, k_physical_memory_base_address, 0, PAGE_READWRITE);
}

