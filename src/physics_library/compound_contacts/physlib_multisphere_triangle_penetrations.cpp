// @flags /O2 /GL-
// A multisphere penetrates a triangle if any sphere's center lies closer to the triangle than
// the sum of their radii. The collector receives the pair only once.

#include "physlib_multisphere_triangle.h"
#include "physlib_agent_queries.h"
#include "physlib_triangle_distance.h"
#include "physlib_multisphere_triangle_penetrations.h"
#include "physlib_triangle_distance_queries.h"
#include "physlib_multisphere_triangle_geometry.h"

// This view of c_physlib_collision_body_pair_collector takes the two typed bodies of this test.
class c_physlib_multisphere_overlap_collector
{
public:
	virtual void destroy(unsigned int flags) {}
	virtual void add_pair(s_physlib_multisphere_query_body const *body_a, s_physlib_multisphere_query_body const *body_b) {}
};

// Places a local corner or sphere center in world space. Each shuffle copies one coordinate to all four components.
inline void physlib_multisphere_overlap_place_point(__m128 &out, c_query_transform const *frame, __m128 const &local_point)
{
	out = _mm_add_ps(_mm_add_ps(
		_mm_mul_ps(frame->axes[0], _mm_shuffle_ps(local_point, local_point, _MM_SHUFFLE(0, 0, 0, 0))),
		_mm_mul_ps(frame->axes[1], _mm_shuffle_ps(local_point, local_point, _MM_SHUFFLE(1, 1, 1, 1)))),
		_mm_add_ps(_mm_mul_ps(frame->axes[2], _mm_shuffle_ps(local_point, local_point, _MM_SHUFFLE(2, 2, 2, 2))), frame->position));
}

__forceinline void physlib_multisphere_overlap_place_points(__m128 *out, c_query_transform const *frame, __m128 const *in, int count)
{
	for (int i = count - 1; i >= 0; i--)
	{
		physlib_multisphere_overlap_place_point(*out, frame, *in);
		out++;
		in++;
	}
}

// Reports the pair once if any sphere penetrates the triangle.
// The overlap test uses the agent's cached terms and excludes exact tangency.
// @retail 0x2f8330
void c_physlib_multisphere_triangle_agent::get_penetrations(void const *multisphere_body, void const *triangle_body, void const *input, void *collector)
{
	s_physlib_multisphere_query_body const *multisphere_side =
		(s_physlib_multisphere_query_body const *)multisphere_body;
	s_physlib_multisphere_query_body const *triangle_side = (s_physlib_multisphere_query_body const *)triangle_body;
	s_physlib_multisphere_query_shape const *spheres =
		(s_physlib_multisphere_query_shape const *)multisphere_side->shape;
	s_physlib_multisphere_query_triangle const *triangle = (s_physlib_multisphere_query_triangle const *)triangle_side->shape;
	__m128 corners[k_physlib_triangle_corner_count];
	__m128 *placed_corners = corners;
	__m128 const *corner = triangle->corners;
	c_query_transform const *frame = &triangle_side->placement->transform;
	for (int i = 0; i < k_physlib_triangle_corner_count; i++)
	{
		physlib_multisphere_overlap_place_point(placed_corners[i], frame, corner[i]);
	}
	__m128 centres[k_physlib_multisphere_capacity];
	__m128 const *const sphere_values = spheres->spheres;
	int const sphere_count = spheres->count;
	physlib_multisphere_overlap_place_points(centres, &multisphere_side->placement->transform, sphere_values, sphere_count);
	for (int i = 0; i < sphere_count; i++)
	{
		float const radii = triangle->radius + sphere_values[i].m128_f32[3];
		s_physlib_point_triangle_distance closest;
		physlib_triangle_get_point_distance(&centres[i], corners, terms, &closest);
		if (closest.distance < radii)
		{
			((c_physlib_multisphere_overlap_collector *)collector)->add_pair(multisphere_side, triangle_side);
			return;
		}
	}
}

// Reports the pair once if any sphere penetrates the triangle. Without an agent, the query computes
// the triangle terms from the local corners. Rotation and translation preserve the edge lengths,
// dot product and area used by the world-space distance test.
// @retail 0x2f84a0
void __cdecl physlib_multisphere_triangle_penetrations(void const *multisphere_body, void const *triangle_body, void const *input, void *collector)
{
	s_physlib_multisphere_query_body const *multisphere_side =
		(s_physlib_multisphere_query_body const *)multisphere_body;
	s_physlib_multisphere_query_body const *triangle_side = (s_physlib_multisphere_query_body const *)triangle_body;
	s_physlib_multisphere_query_shape const *spheres =
		(s_physlib_multisphere_query_shape const *)multisphere_side->shape;
	s_physlib_multisphere_query_triangle const *triangle = (s_physlib_multisphere_query_triangle const *)triangle_side->shape;
	__m128 corners[k_physlib_triangle_corner_count];
	__m128 *placed_corners = corners;
	__m128 const *corner = triangle->corners;
	c_query_transform const *frame = &triangle_side->placement->transform;
	for (int i = 0; i < k_physlib_triangle_corner_count; i++)
	{
		physlib_multisphere_overlap_place_point(placed_corners[i], frame, corner[i]);
	}
	__m128 centres[k_physlib_multisphere_capacity];
	__m128 const *const sphere_values = spheres->spheres;
	int const sphere_count = spheres->count;
	physlib_multisphere_overlap_place_points(centres, &multisphere_side->placement->transform, sphere_values, sphere_count);
	float terms[k_physlib_triangle_term_count];
	physlib_triangle_prepare_barycentric_terms(triangle->corners, terms);
	for (int i = 0; i < sphere_count; i++)
	{
		float const radii = triangle->radius + sphere_values[i].m128_f32[3];
		s_physlib_point_triangle_distance closest;
		physlib_triangle_get_point_distance(&centres[i], corners, terms, &closest);
		if (closest.distance < radii)
		{
			((c_physlib_multisphere_overlap_collector *)collector)->add_pair(multisphere_side, triangle_side);
			return;
		}
	}
}
