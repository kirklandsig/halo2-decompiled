// @flags /O2 /GL- /GX
// Havok (third-party physics library): creating an object that holds two
// reference-counted objects from its description.
#include "paired_shape.h"
typedef c_pair_shape s_havok_paired_shape;

// Creates a shape that retains the first child for bounds and the second for ray queries.
// @retail 0x2fe0c0
s_havok_paired_shape *__cdecl havok_paired_shape_create(s_havok_paired_shape_info const &info)
{
	return new s_havok_paired_shape(info);
}
