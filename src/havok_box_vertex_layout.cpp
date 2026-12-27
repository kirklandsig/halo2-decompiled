// @flags /O2 /GL-
// Havok (third-party physics library): tells how the vertices of a box shape are laid out, and passes a ray
// cast against the shape on to the function that runs it.

#include "box_shape.h"
#include "havok_query_transform.h"

enum
{
	k_havok_box_vertex_count = 8
};

typedef s_havok_shape_vertex_layout s_havok_box_vertex_layout;

// Returns the vertex layout for a box: eight vertices with one vector per vertex.
// The caller supplies the storage.
// @retail 0x2fe330
s_havok_shape_vertex_layout c_box_shape::get_descriptor() const
{
	return s_havok_box_vertex_layout(k_havok_box_vertex_count, (long)sizeof(__m128), true);
}

s_havok_convex_ray_result c_box_shape::cast_ray(s_havok_convex_ray_input const *input, s_havok_convex_ray_output *output) const
{
	s_havok_box_cast_result result = ((c_havok_box_ray_query const *)this)->havok_box_cast_ray(
		(s_havok_segment const *)input, (s_havok_collection_ray_hit *)output);
	s_havok_convex_ray_result hit = { result.value != 0 };
	return hit;
}
