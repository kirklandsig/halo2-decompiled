// @flags /O2 /GL-
// Tells how the vertices of a box shape are laid out, and passes a ray cast against the shape on to the function that
// runs it.

#include "box_shape.h"
#include "physlib_query_transform.h"

enum
{
	k_physlib_box_vertex_count = 8
};

typedef s_physlib_shape_vertex_layout s_physlib_box_vertex_layout;

// Returns the vertex layout for a box: eight vertices with one vector per vertex.
// The caller supplies the storage.
// @retail 0x2fe330
s_physlib_shape_vertex_layout c_box_shape::get_descriptor() const
{
	return s_physlib_box_vertex_layout(k_physlib_box_vertex_count, (long)sizeof(__m128), true);
}

s_physlib_convex_ray_result c_box_shape::cast_ray(s_physlib_convex_ray_input const *input, s_physlib_convex_ray_output *output) const
{
	s_physlib_box_cast_result result = ((c_physlib_box_ray_query const *)this)->physlib_box_cast_ray(
		(s_physlib_segment const *)input, (s_physlib_collection_ray_hit *)output);
	s_physlib_convex_ray_result hit = { result.value != 0 };
	return hit;
}
