// @flags /O2 /GL-
// The agent for a multisphere (up to eight spheres in one shape) and a triangle reports a point on the rounded
// triangle for each sphere within tolerance.
// It measures distances in world space using the triangle terms cached at creation.
// The terms are edge and area measures that turn a point into weights for the three corners.

#include "physlib_multisphere_triangle.h"
#include "physlib_timer_marks.h"
#include "physlib_multisphere_query.h"
#include "physlib_closest_hit_collector.h"
#include "physlib_triangle_distance.h"
#include "physlib_multisphere_triangle_geometry.h"

// Moves local points into world space with the same transformation as c_transformed_point::transform.
// Each shuffle copies one coordinate of the point to all four components.
__forceinline void __cdecl physlib_multisphere_closest_place_points(c_query_transform const *transform, __m128 *out, __m128 const *point, int count)
{
	while (--count >= 0)
	{
		__m128 local_point = *point;
		__m128 z = _mm_add_ps(
			_mm_mul_ps(transform->axes[2], _mm_shuffle_ps(local_point, local_point, k_physlib_splat_z)),
			transform->position);
		__m128 y = _mm_mul_ps(transform->axes[1], _mm_shuffle_ps(local_point, local_point, k_physlib_splat_y));
		__m128 x = _mm_mul_ps(transform->axes[0], _mm_shuffle_ps(local_point, local_point, k_physlib_splat_x));
		*out = _mm_add_ps(_mm_add_ps(x, y), z);
		out++;
		point++;
	}
}

// The fourth component of the contact point holds the signed separation. Overlap makes it negative.
struct s_physlib_multisphere_closest_contact
{
	__m128 point;
	__m128 normal;
	void const *body_a;
	void const *body_b;
};

// This view of c_physlib_collision_point_collector takes the contact record above in place of the shared one.
class c_physlib_multisphere_closest_collector
{
public:
	virtual void destroy(unsigned int flags) {}
	virtual void add_contact(s_physlib_multisphere_closest_contact const *contact) {}
};

// Reports a point on the rounded triangle for every sphere whose surface separation is strictly below tolerance.
// The cached terms depend on edge lengths, dot products and area, which survive the rigid transform.
// @retail 0x2f7f10
void c_physlib_multisphere_triangle_agent::get_closest_points(void const *multisphere_body, void const *triangle_body, void const *input, void *collector)
{
	physlib_timer_try_append("TtMultiSphereTriangle");
	// The dispatcher supplies untyped bodies in multisphere, triangle order.
	s_physlib_multisphere_query_body const *multisphere_side =
		(s_physlib_multisphere_query_body const *)multisphere_body;
	s_physlib_multisphere_query_body const *triangle_side = (s_physlib_multisphere_query_body const *)triangle_body;
	s_physlib_multisphere_query_shape const *spheres =
		(s_physlib_multisphere_query_shape const *)multisphere_side->shape;
	s_physlib_multisphere_query_triangle const *triangle = (s_physlib_multisphere_query_triangle const *)triangle_side->shape;

	// Both sets of points need to be in world space for the distance test.
	__m128 corners[k_physlib_triangle_corner_count];
	physlib_multisphere_closest_place_points(&triangle_side->placement->transform,
		corners, triangle->corners, k_physlib_triangle_corner_count);
	__m128 const *sphere_values = spheres->spheres;
	long const sphere_count = spheres->count;
	__m128 centres[k_physlib_multisphere_capacity];
	physlib_multisphere_closest_place_points(&multisphere_side->placement->transform, centres, sphere_values, sphere_count);
	s_physlib_multisphere_closest_contact contact;
	contact.body_a = multisphere_body;
	contact.body_b = triangle_body;

	// Each sphere contributes at most one point, even at a triangle edge or corner.
	if (sphere_count > 0)
	{
		float const *triangle_terms = terms;
		__m128 const *centre = centres;
		__m128 const *sphere = sphere_values;
		for (int count = sphere_count; count > 0; count--)
		{
			float const radii = triangle->radius + sphere->m128_f32[k_physlib_sphere_radius_lane];
			s_physlib_point_triangle_distance closest;
			physlib_triangle_get_point_distance(centre, corners, triangle_terms, &closest);
			if (radii + ((s_physlib_contact_query_input const *)input)->tolerance > closest.distance)
			{
				// The normal points toward the sphere center. At zero face distance it follows the edge cross product.
				// Step back to the triangle, then out by its radius.
				__m128 const contact_offset = _mm_set_ss(triangle->radius - closest.distance);
				contact.point = _mm_add_ps(*centre,
					_mm_mul_ps(_mm_shuffle_ps(contact_offset, contact_offset, k_physlib_splat_x), closest.normal));
				contact.point.m128_f32[s_physlib_closest_hit::k_physlib_hit_distance_lane] = closest.distance - radii;
				contact.normal = closest.normal;
				((c_physlib_multisphere_closest_collector *)collector)->add_contact(&contact);
			}
			centre++;
			sphere++;
		}
	}
	physlib_timer_try_append("Et");
}
