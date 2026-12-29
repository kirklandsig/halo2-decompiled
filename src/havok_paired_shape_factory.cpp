// @flags /O2 /GL- /GX
// The factory allocates a paired shape from a description and retains both children.
// The first supplies the bounds and screens contacts and casts for the second. Rays go straight to the second.

#include "paired_shape.h"
typedef c_pair_shape s_havok_paired_shape;

// @retail 0x2fe0c0
s_havok_paired_shape *__cdecl havok_paired_shape_create(s_havok_paired_shape_info const &info)
{
	return new s_havok_paired_shape(info);
}
