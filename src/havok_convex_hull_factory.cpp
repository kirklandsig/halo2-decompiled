// @flags /O2 /GL- /GX
// Havok (third-party physics library): making an object from the
// allocator's blocks with tag 0x22.
#include "havok_tagged_objects.h"
#include "allocated_hull_shape.h"

// Allocates a convex hull from a description containing a radius, points and planes.
// @retail 0x2fd0b0
s_havok_convex_hull_shape *__cdecl havok_hull_type_create(void const *source)
{
	return new s_havok_convex_hull_shape(source);
}
