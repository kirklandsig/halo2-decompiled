// @flags /O2 /GL-
// The sphere set describes how to step through its sphere records and uses its bounding box
// to measure how far the shape extends in a given direction.

#include "sphere_set_shape.h"
#include "shape_bounds_projection.h"

typedef s_havok_shape_vertex_layout s_havok_multisphere_vertex_layout;

// The layout uses the sphere count as its kind and a stride of 16 bytes per centre and radius.
// @retail 0x2fc650
s_havok_shape_vertex_layout c_sphere_set_shape::get_descriptor() const
{
	return s_havok_multisphere_vertex_layout(sphere_count, sizeof(spheres[0]), false);
}

float c_sphere_set_shape::reach(__m128 const &direction) const
{
	return ((c_havok_bounded_shape const *)this)->havok_shape_reach_from_bounds(direction);
}
