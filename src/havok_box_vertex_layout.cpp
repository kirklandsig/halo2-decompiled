// @flags /O2 /GL-
// Havok (third-party physics library): tells how the vertices of a box shape are laid out, and passes a ray
// cast against the shape on to the function that runs it.

#include "box_shape.h"

enum
{
	k_havok_box_vertex_count = 8
};

typedef s_havok_shape_vertex_layout s_havok_box_vertex_layout;

// The descriptor gives the vertex count in kind, the stride in bytes and a true validity flag.
// @retail 0x2fe330
s_havok_shape_vertex_layout c_box_shape::get_descriptor() const
{
	return s_havok_box_vertex_layout(k_havok_box_vertex_count, (long)sizeof(__m128), true);
}

struct s_havok_box_cast_result
{
	char value;

	s_havok_box_cast_result(bool value_) : value((char)value_) {}
};

struct s_havok_box_cast_segment;
struct s_havok_collection_ray_hit;

// The ray test reads the box's half extents at the same offset as in c_box_shape.
class c_havok_box_ray_query
{
public:
	char unknown0[0x10];
	__m128 half_extents;

	s_havok_box_cast_result havok_box_cast_ray(s_havok_box_cast_segment const *segment, s_havok_collection_ray_hit *hit) const;
};

s_havok_convex_ray_result c_box_shape::cast_ray(s_havok_convex_ray_input const *input, s_havok_convex_ray_output *output) const
{
	s_havok_box_cast_result result = ((c_havok_box_ray_query const *)this)->havok_box_cast_ray(
		(s_havok_box_cast_segment const *)input, (s_havok_collection_ray_hit *)output);
	s_havok_convex_ray_result hit = { result.value != 0 };
	return hit;
}
