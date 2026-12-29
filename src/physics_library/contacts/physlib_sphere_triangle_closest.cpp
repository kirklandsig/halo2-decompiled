// @flags /O2 /GL-
// These queries report the closest point on a rounded triangle when its gap from a sphere is below tolerance.
// They transform the triangle's corners into world space and subtract both radii from the distance
// between the sphere's center and the triangle. The pair's collision agent caches the terms
// that locate the point relative to the corners. The standalone query computes them afresh.
#include "physlib_shuffle_orders.h"
#include "physlib_closest_hit_collector.h"
#include "physlib_agent_queries.h"
#include "physlib_triangle_distance.h"
#include "physlib_timer_marks.h"
#include "physlib_sphere_triangle.h"
#include "physlib_sphere_triangle_creation.h"
#include "physlib_sphere_triangle_closest.h"
#include "physlib_triangle_distance_queries.h"

// The normal points towards the sphere's center. If the center lies on the face, the order
// of the corners determines the normal. The fourth component of the position holds the
// signed separation after subtracting both radii.
struct s_physlib_sphere_triangle_closest_contact
{
	__m128 position;
	__m128 normal;
	s_physlib_sphere_triangle_test_body const *a;
	s_physlib_sphere_triangle_test_body const *b;
};

class c_physlib_sphere_triangle_collector
{
public:
	virtual void unused_destructor_slot() {}
	virtual void add_contact(s_physlib_sphere_triangle_closest_contact const *contact) {}
};

inline void physlib_sphere_triangle_place_corner(__m128 &out, c_query_transform const *frame, __m128 const &p)
{
	out = _mm_add_ps(_mm_add_ps(
		_mm_mul_ps(frame->axes[0], _mm_shuffle_ps(p, p, k_shuffle_splat_x)),
		_mm_mul_ps(frame->axes[1], _mm_shuffle_ps(p, p, k_shuffle_splat_y))),
		_mm_add_ps(_mm_mul_ps(frame->axes[2], _mm_shuffle_ps(p, p, k_shuffle_splat_z)), frame->position));
}

inline __m128 physlib_sphere_triangle_splat(float value)
{
	__m128 const single = _mm_set_ss(value);
	return _mm_shuffle_ps(single, single, k_shuffle_splat_x);
}

// Finds the closest point on the rounded triangle and classifies the hit.
// A gap at or above the tolerance returns 0. A face projection returns 1 if all three
// barycentric weights exceed -0.001. These weights give the projected point as a weighted
// sum of the three corners. A negative weight puts it beyond the edge opposite that corner,
// so the test accepts projections slightly outside the face.
// An edge or corner hit returns 2.
// The triangle's radius rounds its face, edges and corners. The contact lies one radius
// along the normal from the face projection or the nearest point on an edge or corner.
__forceinline int __cdecl physlib_sphere_triangle_find_closest(s_physlib_sphere_triangle_test_body const *a, s_physlib_sphere_triangle_test_body const *b, s_physlib_contact_query_input const *input, float const *terms, s_physlib_sphere_triangle_closest_contact *contact)
{
	s_physlib_sphere_triangle_test_shape const *sphere = a->shape;
	s_physlib_sphere_triangle_test_shape const *triangle = b->shape;
	__m128 const *centre = &a->placement->transform.position;
	__m128 corners[k_physlib_triangle_corner_count];
	__m128 *out = corners;
	__m128 const *in = triangle->corners;
	int count = k_physlib_triangle_corner_count;
	while (--count >= 0)
	{
		physlib_sphere_triangle_place_corner(*out, &b->placement->transform, *in);
		out++;
		in++;
	}
	s_physlib_point_triangle_distance closest;
	int edge_or_vertex = physlib_triangle_get_point_distance(centre, corners, terms, &closest);
	float const radii = sphere->radius + triangle->radius;
	if (radii + input->tolerance > closest.distance)
	{
		contact->position = _mm_add_ps(*centre,
			_mm_mul_ps(physlib_sphere_triangle_splat(triangle->radius - closest.distance), closest.normal));
		contact->normal = closest.normal;
		contact->position.m128_f32[s_physlib_closest_hit::k_physlib_hit_distance_lane] = closest.distance - radii;
		if (edge_or_vertex == 0)
			return _physlib_sphere_triangle_face;
		else
			return _physlib_sphere_triangle_edge_or_corner;
	}
	return _physlib_sphere_triangle_miss;
}

// Reports a point within tolerance using the agent's cached projection terms.
// Both entry points receive the bodies and the point collector through the generic pair interface.
// @retail 0x2f1270
void c_physlib_sphere_triangle_agent::get_closest_points(void const *sphere_body, void const *triangle_body, void const *query, void *collector)
{
	physlib_timer_try_append("TtSphereTriangle");
	s_physlib_sphere_triangle_test_body const *a = (s_physlib_sphere_triangle_test_body const *)sphere_body;
	s_physlib_sphere_triangle_test_body const *b = (s_physlib_sphere_triangle_test_body const *)triangle_body;
	s_physlib_sphere_triangle_closest_contact contact;
	contact.a = a;
	contact.b = b;
	if (physlib_sphere_triangle_find_closest(a, b, (s_physlib_contact_query_input const *)query, terms, &contact))
	{
		((c_physlib_sphere_triangle_collector *)collector)->add_contact(&contact);
	}
	physlib_timer_try_append("Et");
}

// Reports a point on the rounded triangle when the gap to the sphere is below tolerance.
// Without an agent to cache the barycentric terms, each query computes them from the local corners.
// @retail 0x2f13e0
void __cdecl physlib_sphere_triangle_closest_points(void const *sphere_body, void const *triangle_body, void const *query, void *collector)
{
	physlib_timer_try_append("TtSphereTriangle");
	s_physlib_sphere_triangle_test_body const *a = (s_physlib_sphere_triangle_test_body const *)sphere_body;
	s_physlib_sphere_triangle_test_body const *b = (s_physlib_sphere_triangle_test_body const *)triangle_body;
	float terms[k_physlib_triangle_term_count];
	physlib_triangle_prepare_barycentric_terms(b->shape->corners, terms);
	s_physlib_sphere_triangle_closest_contact contact;
	contact.a = a;
	contact.b = b;
	if (physlib_sphere_triangle_find_closest(a, b, (s_physlib_contact_query_input const *)query, terms, &contact))
	{
		((c_physlib_sphere_triangle_collector *)collector)->add_contact(&contact);
	}
	physlib_timer_try_append("Et");
}
