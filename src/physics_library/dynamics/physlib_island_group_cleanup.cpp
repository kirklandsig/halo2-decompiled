// @flags /O2 /GL- /GX
// After an island split, each connected group's body indices are freed before the base destructor
// releases the array of groups.
#include "physlib_island_groups.h"

// @retail 0x372300
s_physlib_island_split_groups::~s_physlib_island_split_groups()
{
	for (int i = 0; i < size; i++)
	{
		long *indices = data[i].data;
		g_physlib_block_allocator->deallocate(indices);
	}
}
