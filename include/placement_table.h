/* PLACEMENT_TABLE.H: the structure bsp's table of placed objects (g_loaded_level_section
   +0x238): the blocks at +0x14, the records at +0x1c and the ranges at +0x24
   that the placement drawing and its collision test read. NULL when the bsp
   has none. The test leaves no code and retail does not show it: with it
   placement_submit_visible matches wherever the linker puts its symbols (PR #2304). */
#ifndef PLACEMENT_TABLE_H
#define PLACEMENT_TABLE_H

#include "globals.h"

inline byte *placement_table_get(void)
{
	byte *table = *(byte **)((byte *)g_loaded_level_section + 0x238);
	if (table)
		return table;
	return NULL;
}

#endif
