// @flags /O2 /GL- /GX
// Havok (third-party physics library): the destructor of a list of groups,
// which frees each group's index list before the list's own storage.
#include "joined_groups_3720a0.h"

// Owns the list of connected groups and frees the body indices of each group after an island split.
// @retail 0x372300
s_havok_island_split_groups::~s_havok_island_split_groups()
{
	for (int i = 0; i < size; i++)
	{
		long *indices = data[i].data;
		g_havok_block_allocator->release(indices);
	}
}
