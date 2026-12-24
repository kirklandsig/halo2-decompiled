// @flags /O2 /Gr
/* Sets up the game's physical memory, the range from 0x61000 to 0x3145000 (about 49 MB), and the stack of
   stages that share it out (physical_memory_stages.h). */

#include "base_definitions.h"
#include "physical_memory_stages.h"
#include <xtl.h>
#include <string.h>

// Reserves the whole range and starts the first stage with all of it free. The result of the reservation is
// not checked.
// @retail 0x12b400
void physical_memory_reserve_game_range(void)
{
	memset(&g_physical_memory_stages, 0, sizeof(g_physical_memory_stages));
	g_physical_memory_stages.heap_depth = 0;
	g_physical_memory_stages.base_address = 0x61000;
	g_physical_memory_stages.memory_limit = 0x3145000;
	g_physical_memory_stages.stage_bottoms[0] = 0x61000;
	g_physical_memory_stages.stage_tops[0] = 0x3145000;
	XPhysicalAlloc(0x3145000 - 0x61000, 0x61000, 0, PAGE_READWRITE);
}

