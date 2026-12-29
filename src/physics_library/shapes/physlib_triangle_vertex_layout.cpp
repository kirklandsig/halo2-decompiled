// @flags /O2 /GL-
// The vertex layout tells collision queries how to read a triangle's three corners.

#include "triangle_shape.h"

// Returns the layout for three vertices, 16 bytes apart. The true flag means the caller
// supplies their storage.
// The caller receives the descriptor by value through a hidden return pointer.
// @retail 0x2fcb50
s_physlib_shape_vertex_layout c_triangle_shape::get_descriptor() const
{
	return s_physlib_shape_vertex_layout(k_triangle_corner_count, (long)sizeof(__m128), true);
}
