// @flags /O2 /GL-
// Havok (third-party physics library): an accessor that returns a small
// descriptor by value (hidden return pointer).

#include "sphere_set_shape.h"
#include "shape_bounds_projection.h"

typedef s_havok_shape_vertex_layout descriptor_2fc650;

// @retail 0x2fc650
s_havok_shape_vertex_layout c_sphere_set_shape::get_descriptor() const
{
	return descriptor_2fc650(field_c, 0x10, false);
}

float c_sphere_set_shape::reach(__m128 const &direction) const
{
	return ((c_havok_bounded_shape const *)this)->havok_shape_reach_from_bounds(direction);
}
