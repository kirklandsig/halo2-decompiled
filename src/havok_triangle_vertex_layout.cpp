// @flags /O2 /GL-
// The vertex layout tells collision queries how to read a triangle's three corners.
// The kind field holds the vertex count and the stride is 16 bytes.

#include "triangle_shape.h"

// The caller receives the descriptor by value through a hidden return pointer.
// @retail 0x2fcb50
s_havok_shape_vertex_layout c_triangle_shape::get_descriptor() const
{
	return s_havok_shape_vertex_layout(3, 0x10, true);
}
