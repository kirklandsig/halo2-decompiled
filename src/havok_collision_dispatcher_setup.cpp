// @flags /O2 /GL-
// Havok (third-party physics library): the constructor of the object that
// dispatches pair queries by the two shapes' types: an empty object in every
// slot of its 8x8 table of shared objects, a mask for each of 32 types, two
// empty arrays, and its 32x32 tables of handlers reset to their defaults
// (0x2e5990).
#include "dispatcher_views_2e5990.h"

// @retail 0x2e5fd0
s_1c3a40::s_1c3a40(void *default_entry_, referenced_2d88a0 *empty)
	: dispatcher_base_2e5fd0(default_entry_)
{
	field_4d8c = false;
	field_4d8d = true;
	for (int i = 0; i < 8; i++)
	{
		for (int j = 0; j < 8; j++)
		{
			shared[i][j] = empty;
			if (empty)
			{
				empty->reference_count++;
			}
		}
	}
	for (int type = 0; type < 32; type++)
	{
		type_mask[type] = 1 << type;
	}
	((table_2e5990 *)this)->reset();
}
