// @flags /O2 /GL- /GX
// The dispatcher uses this factory for convex pairs with one or two swept shapes.
// The test in havok_shape_kinds_use_convex_pair recognizes the factory in the pair table.
#include "havok_convex_pair.h"
#include "havok_swept_pair_create.h"

// The new agent starts with its moving_sides field cleared.
// @retail 0x2dae40
void *__cdecl havok_swept_pair_agent_create(long first_side, long second_side, long collision_input, long contact_owner)
{
	return new c_havok_swept_pair_agent((s_havok_transform_agent_side const *)first_side,
		(s_havok_transform_agent_side const *)second_side, contact_owner);
}
