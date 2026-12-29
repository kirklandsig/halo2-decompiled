// @flags /O2 /GL-
// Sphere and box queries report either a contact point or an overlapping pair.
// The box radius rounds its edges and corners. A collector receives each result as the query finds it.
// Timing marks surround each query, including the call to the collector.
#include "physlib_shuffle_orders.h"
#include "physlib_timer_marks.h"
#include "sphere_box_contact.h"
#include "physlib_sphere_box_queries.h"
#include "physlib_agent_queries.h"

// A point in the frame of the world or of the box.
struct s_physlib_sphere_box_point
{
	__m128 value;

	// Takes a point from the transform's own frame to the frame that the transform is given in.
	void set_transformed(c_query_transform const *transform, __m128 const *point)
	{
		__m128 p = *point;
		__m128 z = _mm_add_ps(_mm_mul_ps(transform->axes[2], _mm_shuffle_ps(p, p, k_shuffle_splat_z)), transform->position);
		__m128 y = _mm_mul_ps(transform->axes[1], _mm_shuffle_ps(p, p, k_shuffle_splat_y));
		__m128 x = _mm_mul_ps(transform->axes[0], _mm_shuffle_ps(p, p, k_shuffle_splat_x));
		value = _mm_add_ps(_mm_add_ps(x, y), z);
	}
};

class c_physlib_sphere_box_overlap_collector
{
public:
	virtual void destructor_slot() {}
	virtual void add_pair(s_physlib_sphere_box_body const *a, s_physlib_sphere_box_body const *b) {}
};

struct s_physlib_sphere_box_hit
{
	s_physlib_sphere_box_contact where;
	s_physlib_sphere_box_body const *a;
	s_physlib_sphere_box_body const *b;
};

class c_physlib_sphere_box_collector
{
public:
	virtual void destructor_slot() {}
	virtual void add_contact(s_physlib_sphere_box_hit const *contact) {}
};

// Reports the contact of a sphere and a box to the collector. A pair that is too far apart reports nothing.
// The caller must supply a collector. Both closest-point queries use this function.
// Outside the box they accept separation up to and including the tolerance.
// When the sphere center is inside or on the box, the nearest face supplies the normal
// and the queries skip the tolerance test.
__forceinline void physlib_sphere_box_report_contact(void const *sphere_body, void const *box_body, void const *input, void *collector)
{
	physlib_timer_try_append("TtSphereBox");
	s_physlib_sphere_box_hit contact;
	contact.a = (s_physlib_sphere_box_body const *)sphere_body;
	contact.b = (s_physlib_sphere_box_body const *)box_body;
	if (physlib_sphere_box_compute_contact(sphere_body, box_body, input, contact.where))
	{
		((c_physlib_sphere_box_collector *)collector)->add_contact(&contact);
	}
	physlib_timer_try_append("Et");
}

// Report the closest point on the rounded box to the collector if the contact test succeeds.
// This query serves a pair that has an agent.
// @retail 0x2f1ea0
void c_physlib_sphere_box_closest_view::physlib_sphere_box_agent_closest(
	void const *sphere_body, void const *box_body, void const *input, void *collector)
{
	physlib_sphere_box_report_contact(sphere_body, box_body, input, collector);
}

// Report the closest point on the rounded box to the collector if the contact test succeeds.
// This query serves a pair without an agent.
// @retail 0x2f2130
void __cdecl physlib_sphere_box_closest_points(void const *sphere_body, void const *box_body, void const *input, void *collector)
{
	physlib_sphere_box_report_contact(sphere_body, box_body, input, collector);
}

// Reports the pair if the sphere and the box overlap.
// The distance from the center to the box must be less than the sum of the sphere and rounding radii.
// @retail 0x2f23c0
void __cdecl physlib_sphere_box_penetrations(s_physlib_sphere_box_body const *sphere_body, s_physlib_sphere_box_body const *box_body, void const *input, c_physlib_sphere_box_overlap_collector *collector)
{
	physlib_timer_try_append("TtSphereBox");
	s_physlib_sphere_radius_view const *sphere = (s_physlib_sphere_radius_view const *)sphere_body->shape;
	s_physlib_rounded_box_geometry const *box = (s_physlib_rounded_box_geometry const *)box_body->shape;
	__m128 const *centre = &sphere_body->motion->transform.position;
	c_query_point local;
	local.inverse_transform(&box_body->motion->transform, centre);
	// The masks separate signs from magnitudes so each coordinate can be clamped to the box.
	__m128 const sign = _mm_and_ps(local.value, *(__m128 const *)g_physlib_sign_mask);
	__m128 const magnitude = _mm_and_ps(local.value, *(__m128 const *)g_physlib_magnitude_mask);
	s_physlib_sphere_box_point nearest_local;
	nearest_local.value = _mm_xor_ps(_mm_min_ps(magnitude, box->half_extents), sign);
	s_physlib_sphere_box_point nearest_world;
	nearest_world.set_transformed(&box_body->motion->transform, &nearest_local.value);
	__m128 const offset = _mm_sub_ps(nearest_world.value, *centre);
	__m128 const squares = _mm_mul_ps(offset, offset);
	float distance_squared;
	_mm_store_ss(&distance_squared, _mm_add_ss(_mm_shuffle_ps(squares, squares, k_shuffle_splat_z),
		_mm_add_ss(_mm_shuffle_ps(squares, squares, k_shuffle_splat_y), squares)));
	float const radius = box->radius + sphere->radius;
	if (distance_squared < radius * radius)
	{
		collector->add_pair(sphere_body, box_body);
	}
	physlib_timer_try_append("Et");
}
