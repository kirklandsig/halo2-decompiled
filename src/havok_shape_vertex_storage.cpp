// @flags /O2 /GL-
// A sphere set exposes all its centres and radii as one block of vertex data.
// The block starts at offset 0x10 regardless of the requested index.

#include "sphere_set_shape.h"

// @retail 0x2ddcc0
long *c_shape_first_vector::get_vertex_storage(long index)
{
    return &vertex_storage;
}

long *c_sphere_set_shape::get_vertex_storage(long index)
{
	return ((c_shape_first_vector *)this)->get_vertex_storage(index);
}
