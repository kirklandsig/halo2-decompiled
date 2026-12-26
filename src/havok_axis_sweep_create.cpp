// @flags /O2 /GL- /GX
// Havok (third-party physics library): creates the three-axis sweep with which the world finds overlapping
// boxes, and destroys it.
#include "havok_axis_sweep.h"

// The sweep covers the space between two corners, given by the addresses of their vectors. `count` is the
// number of parts to divide the x axis into. It rounds down to a power of two, and 0 counts as 1.
// More than 256 parts after rounding overrun the endpoint storage.
// @retail 0x2e4f70
c_havok_world_broadphase *__cdecl havok_axis_sweep_create(long bounds_minimum, long bounds_maximum, int count)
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
	return new c_havok_world_broadphase(bounds_minimum, bounds_maximum, bits);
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
