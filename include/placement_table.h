/* Gives the loaded structure bsp's table of placed objects, the small repeated models and quads that are
   drawn in batches. At +0x14 it has the geometry blocks (0x2c bytes each), at +0x1c the records of the
   batches (24 bytes) and at +0x24 the records' ranges for each node of the octree (24 bytes). */
#ifndef PLACEMENT_TABLE_H
#define PLACEMENT_TABLE_H

#include "globals.h"

/* NULL when the bsp has no table. The test is written this way to match the original's code. */
inline byte *placement_table_get(void)
{
	byte *table = *(byte **)((byte *)g_loaded_level_section + 0x238);
	if (table)
		return table;
	return NULL;
}

#endif
