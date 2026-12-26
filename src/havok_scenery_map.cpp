// @flags /O2 /Gr
/* Havok uses this table to look up live scenery objects by their scenario mapping indices. */
#include "base_definitions.h"
#include <string.h>
#include "havok_scenery_map.h"

long *g_havok_scenery_map;

// Lifecycle entry 59 resets all 2000 slots to NONE when a new map starts.
// @retail 0x1c2670
void havok_scenery_map_clear(void)
{
	memset(g_havok_scenery_map, 0xff, k_havok_scenery_map_capacity * sizeof(long));
}
