// @flags /O2 /GL-
// Capsules and sphere sets expose their vertex data as one block.
// A capsule stores its two endpoints there. A sphere set stores its centers and radii.
// The block starts at offset 0x10. Both functions ignore their argument.
// In the same virtual slot, spheres and boxes take a buffer for the vertices.

#include "sphere_set_shape.h"

// Returns the address of the block. Capsules and allocated sphere sets call this version.
// @retail 0x2ddcc0
long *c_shape_first_vector::get_vertex_storage(long index)
{
	return &vertex_storage;
}

// Sphere sets in physics model and vehicle tags use this version. It returns the start of the sphere array.
long *c_sphere_set_shape::get_vertex_storage(long index)
{
	return (long *)&spheres;
}
