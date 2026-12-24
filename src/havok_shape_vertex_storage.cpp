// @flags /O2 /GL-
// Havok (third-party physics library): returns the address of the member
// at offset 0x10; its argument is unused.

#include "sphere_set_shape.h"

// @retail 0x2ddcc0
long *c_shape_first_vector::get_vertex_storage(long arg_0)
{
    return &vertex_storage;
}

long *c_sphere_set_shape::get_vertex_storage(long index)
{
	return ((c_shape_first_vector *)this)->get_vertex_storage(index);
}
