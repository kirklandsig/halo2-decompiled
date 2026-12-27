// @flags /O2 /GL- /GX
// Havok (third-party physics library): creates the three-axis sweep with which the world finds overlapping
// boxes, and destroys it.
#include "havok_axis_sweep.h"

// Creates a three-axis sweep between the two given corners for the world to find overlapping boxes.
// `count` divides the x axis into that many parts, rounded down to a power of two, with 0 counting as 1.
// More than 256 parts after rounding overrun the endpoint storage.
// @retail 0x2e4f70
c_havok_world_broadphase *__cdecl havok_axis_sweep_create(
	long bounds_minimum_address, long bounds_maximum_address, int count)
{
	if (count == 0)
	{
		count = 1;
	}
	int bits = -1;
	while (count > 0)
	{
		count >>= 1;
		bits++;
	}
	return new c_havok_world_broadphase(bounds_minimum_address, bounds_maximum_address, bits);
}

// Releases the grid cells with their lists; the boxes and the axes release their own storage.
// @retail 0x2e4ff0
c_havok_axis_sweep::~c_havok_axis_sweep()
{
	for (int i = 0; i < boundary_count; i++)
	{
		entries[i].~s_havok_sweep_grid_entry();
	}
	s_havok_sweep_grid_entry *block = entries;
	g_havok_block_allocator->deallocate(block);
}
