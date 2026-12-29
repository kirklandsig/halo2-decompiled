// @flags /O2 /GL- /GX
// The dispatcher uses this factory for convex pairs with one or two swept shapes.
// The test in physlib_shape_kinds_use_convex_pair recognizes the factory in the pair table.
#include "physlib_convex_pair.h"
#include "physlib_swept_pair_create.h"

// Returns a new swept pair agent for the two shapes and their contact owner. Both bits of its
// moving_sides field start clear because neither shape has swept yet.
// @retail 0x2dae40
void *__cdecl physlib_swept_pair_agent_create(long first_side, long second_side, long collision_input,
	long contact_owner)
{
	return new c_physlib_swept_pair_agent((s_physlib_transform_agent_side const *)first_side,
		(s_physlib_transform_agent_side const *)second_side, contact_owner);
}
