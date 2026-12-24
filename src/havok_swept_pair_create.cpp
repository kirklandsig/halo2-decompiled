// @flags /O2 /GL- /GX
// Havok (third-party physics library): creating the object kept for a pair of
// convex shapes, of a kind that adds a cleared word after it (havok_shape_kinds_use_convex_pair looks
// for this function in the pair table).
#include "havok_convex_pair.h"

// Creates the object that follows a pair of convex shapes of which one or both may sweep.
// @retail 0x2dae40
void *__cdecl havok_swept_pair_agent_create(long arg_0, long arg_1, long arg_2, long value)
{
	return new c_havok_swept_pair_agent((s_havok_transform_agent_side const *)arg_0, (s_havok_transform_agent_side const *)arg_1, value);
}
