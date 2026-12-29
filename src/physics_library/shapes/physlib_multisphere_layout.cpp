// @flags /O2 /GL-
// The sphere set describes how to step through its sphere records and uses its bounding box
// to bound how far the shape extends in a given direction.

#include "sphere_set_shape.h"
#include "shape_bounds_projection.h"

typedef s_physlib_shape_vertex_layout s_physlib_multisphere_vertex_layout;

// The layout gives the sphere count and a stride of 16 bytes per center and radius.
// The shape supplies its own storage, so uses_caller_storage is false.
// @retail 0x2fc650
s_physlib_shape_vertex_layout c_sphere_set_shape::get_descriptor() const
{
	return s_physlib_multisphere_vertex_layout(sphere_count, sizeof(spheres[0]), false);
}

// Returns the largest dot product of direction with a corner of the shape's local bounding box.
// The shared query uses only the shape's bounds. The direction need not have unit length.
float c_sphere_set_shape::reach(__m128 const &direction) const
{
	return ((c_physlib_bounded_shape const *)this)->physlib_shape_reach_from_bounds(direction);
}
