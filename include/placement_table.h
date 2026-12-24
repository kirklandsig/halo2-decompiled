/* Gives the loaded structure bsp's table of placed objects, the small repeated models and quads that are
   drawn in batches. Pointers at +0x14, +0x1c and +0x24 lead to geometry blocks (0x2c bytes each),
   batch records (24 bytes) and octree nodes (24 bytes). Each node holds child indices and a batch range. */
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
