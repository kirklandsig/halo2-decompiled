// @flags /O2 /GL- /GX
// Havok (third-party physics library): creating an object of 0x80 bytes
// sized by the number of bits a count needs, and destroying one.
#include "havok_tagged_objects.h"

// the object for a count of at least one, built with the position of the
// count's highest set bit
// @retail 0x2e4f70
c_havok_world_broadphase *__cdecl havok_axis_sweep_create(long arg_0, long arg_1, int count)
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
	return new c_havok_world_broadphase(arg_0, arg_1, bits);
}

// Maintains sorted box endpoints on three axes for overlap detection, bounds queries and casts.
// @retail 0x2e4ff0
c_havok_axis_sweep::~c_havok_axis_sweep()
{
	for (int i = 0; i < entry_count; i++)
	{
		entries[i].~s_havok_sweep_grid_entry();
	}
	s_havok_sweep_grid_entry *block = entries;
	g_havok_block_allocator->release(block);
}
