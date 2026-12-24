// @flags /O2 /GL- /GX
// Havok (third-party physics library): creating an object that holds two
// reference-counted objects from its description.
#include "paired_shape.h"
typedef c_pair_shape pair_2fe200;

// Creates a shape that retains the first child for bounds and the second for ray queries.
// @retail 0x2fe0c0
pair_2fe200 *__cdecl havok_paired_shape_create(s_havok_paired_shape_info const &info)
{
	return new pair_2fe200(info);
}
