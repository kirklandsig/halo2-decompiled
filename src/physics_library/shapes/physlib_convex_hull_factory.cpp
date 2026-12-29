// @flags /O2 /GL- /GX
// The physics library builds a convex hull from a radius, points and planes.
// The hull uses the allocation tag for shapes (_physlib_memory_tag_shape, 0x22) and keeps its own copies
// of the points and planes.

#include "physlib_convex_hull_factory.h"
#include "allocated_hull_shape.h"

// Returns a new convex hull built from its description, an s_physlib_convex_hull_description.
// @retail 0x2fd0b0
s_physlib_convex_hull_shape *__cdecl physlib_hull_type_create(void const *description)
{
	return new s_physlib_convex_hull_shape(description);
}
