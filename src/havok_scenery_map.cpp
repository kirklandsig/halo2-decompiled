// @flags /O2 /Gr
/* HAVOK_SCENERY_MAP.CPP: a lifecycle callback (entry 59, field_c_5) */

#include "base_definitions.h"
#include <string.h>

long *g_51e9cc;

// Clears all 2000 scenery object indices in the lookup table for the new map.
// @retail 0x1c2670
void havok_scenery_map_clear(void)
{
	memset(g_51e9cc, 0xff, 0x7d0 * sizeof(long));
}
