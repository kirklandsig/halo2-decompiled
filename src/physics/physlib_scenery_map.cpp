// @flags /O2 /Gr
/* The physics library uses this table to find the live object of a scenery shape in the level's physics.
   The low 16 bits of the shape's key select a slot. A scenery placement in the scenario names
   its slot by a mapping index that starts at one. */
#include "base_definitions.h"
#include <string.h>
#include "physlib_scenery_map.h"

long *g_physlib_scenery_map;

// Reset all 2000 scenery slots to NONE when a new map starts.
// Entry 59 in the game subsystem callback table calls this function.
// @retail 0x1c2670
void physlib_scenery_map_clear(void)
{
	memset(g_physlib_scenery_map, 0xff, k_physlib_scenery_map_capacity * sizeof(long));
}
