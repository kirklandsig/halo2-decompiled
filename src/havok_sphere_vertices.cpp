// @flags /O2 /GL-
// These queries give a sphere's vertex layout, support vertex and world bounds.
// The sphere counts as a single vertex at its center. The convex pair tests subtract its radius from the distance
// later. So the support vertex, the farthest vertex in a given direction, is always the local origin. Support queries
// return zero in all four components. The separate vertex query havok_sphere_get_vertices puts the radius in the fourth
// component.
#include <xmmintrin.h>
#include "havok_shape_vertex_layout.h"
#include "havok_query_transform.h"
#include "havok_tag_shape_queries.h"

struct s_havok_sphere_placement
{
	__m128 axes[k_havok_query_axis_count];
	__m128 centre;
};
CHECK_OFFSET(s_havok_sphere_placement, centre, 0x30);

// Returns the layout of the sphere's vertices: one vector, written into the caller's buffer.
// @retail 0x2decd0
s_havok_shape_vertex_layout c_havok_centered_sphere::get_descriptor() const
{
	return s_havok_shape_vertex_layout(1, (long)sizeof(__m128), /* uses_caller_storage */ true);
}

// Writes the local centre for any support direction.
// @retail 0x2decf0
void c_havok_centered_sphere::havok_sphere_get_support_vertex(long direction_address, __m128 *out) const
{
	*out = _mm_setzero_ps();
}

// Writes one copy of the local centre per requested index.
// @retail 0x2ded10
void c_havok_centered_sphere::havok_sphere_gather_vertices(long indices_address, int count, __m128 *out) const
{
	for (int i = count - 1; i >= 0; i--)
	{
		*out = _mm_setzero_ps();
		out++;
	}
}

// Writes the only vertex, the local centre.
// @retail 0x2ded40
void c_havok_centered_sphere::havok_sphere_get_first_vertex(__m128 *out) const
{
	*out = _mm_setzero_ps();
}

// Writes the sphere's world bounds with the tolerance added on each side.
// The first corner gives the minimum and the second gives the maximum.
// @retail 0x2ded60
void c_havok_centered_sphere::get_bounds(const s_havok_sphere_placement *transform, float tolerance, __m128 *out) const
{
	__m128 extent = _mm_set_ps1(tolerance + radius);
	out[0] = _mm_sub_ps(transform->centre, extent);
	out[1] = _mm_add_ps(transform->centre, extent);
}
