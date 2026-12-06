// @flags /O2 /GL- /GX
// Havok (third-party physics library): creating the object holding a copy of
// a list of points from its description.
#include "allocated_primitive_shapes.h"

// @retail 0x2fc550
points_2fca10 *__cdecl function_2fc550(points_info_2fca10 const &info)
{
	return new points_2fca10(info);
}
