// @flags /O2 /GL-
// Havok (third-party physics library): an accessor that returns a small
// descriptor by value (hidden return pointer).

#include "triangle_shape.h"

// @retail 0x2fcb50
s_havok_shape_vertex_layout c_triangle_shape::get_descriptor() const
{
	return s_havok_shape_vertex_layout(3, 0x10, true);
}
