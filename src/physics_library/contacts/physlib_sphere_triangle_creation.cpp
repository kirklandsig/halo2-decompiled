// @flags /O2 /GL- /GX
// Creates the collision agents for a sphere and a triangle in either order, and tests such a pair for a contact.
// Each agent caches the barycentric terms for projecting the sphere center onto the triangle.
// These terms give the weights of the three corners at the projected point.
// The contact test is physlib_sphere_triangle_get_contact. The sphere welder (physlib_sphere_contact_welding.cpp)
// updates a sphere against a collection of shapes. It calls the test for each nearby triangle that passes the filter
// so it can discard edge and corner hits that duplicate a contact at the same or a smaller distance.
#include <xmmintrin.h>
#include "physlib_shuffle_orders.h"
#include "physlib_closest_hit_collector.h"
#include "physlib_transform_agent.h"
#include "physlib_triangle_distance.h"
#include "physlib_sphere_triangle.h"
#include "physlib_sphere_triangle_creation.h"

// Creates the sphere-first agent with no contact yet. Only the triangle and contact owner matter.
// The dispatcher passes the triangle body, whose first field is the shape pointer.
// @retail 0x2f0e70
c_physlib_sphere_triangle_agent *__cdecl physlib_sphere_triangle_agent_create(s_physlib_transform_agent_side const *sphere_body, s_physlib_sphere_query_triangle const **triangle_body, s_physlib_transform_factory_table **collision_input, long contact_owner)
{
	return new c_physlib_sphere_triangle_agent(triangle_body, contact_owner);
}

// Creates the triangle-first agent, which reverses the sphere-first results.
// @retail 0x2f0ef0
c_physlib_triangle_sphere_agent *__cdecl physlib_triangle_sphere_agent_create(s_physlib_sphere_query_triangle const **triangle_body, c_physlib_shape_type_view **sphere_body, s_physlib_transform_factory_table **collision_input, long contact_owner)
{
	return new c_physlib_triangle_sphere_agent(triangle_body, contact_owner);
}

struct s_physlib_sphere_triangle_test_point
{
	__m128 value;

	s_physlib_sphere_triangle_test_point &operator=(__m128 const &point)
	{
		value = point;
		return *this;
	}

	// Places a triangle corner in world space. Each splat repeats one coordinate to scale its axis.
	void set_transformed(c_query_transform const *transform, __m128 const *point)
	{
		__m128 p = *point;
		__m128 z = _mm_add_ps(_mm_mul_ps(transform->axes[2], _mm_shuffle_ps(p, p, k_shuffle_splat_z)), transform->position);
		__m128 y = _mm_mul_ps(transform->axes[1], _mm_shuffle_ps(p, p, k_shuffle_splat_y));
		__m128 x = _mm_mul_ps(transform->axes[0], _mm_shuffle_ps(p, p, k_shuffle_splat_x));
		value = _mm_add_ps(_mm_add_ps(x, y), z);
	}
};

// The fourth component of the point holds the signed separation after subtracting both radii.
struct s_physlib_sphere_triangle_test_contact
{
	__m128 point;
	s_physlib_sphere_triangle_test_point normal;
};

// Finds the contact of a sphere with a rounded triangle and classifies the hit.
// A rounded triangle extends by its own radius in every direction. A face hit just beyond an edge
// can place the point outside that surface.
// The test returns 0 when separation reaches or exceeds the tolerance.
// A contact returns 1 if all three corner weights of the projected point exceed -0.001.
// This lets a point just beyond an edge count as a face hit. Other contacts return 2 for an edge or corner.
// The normal faces the sphere's center. At zero face distance the corner order sets its direction.
// @retail 0x2f0f70
int __cdecl physlib_sphere_triangle_get_contact(s_physlib_sphere_triangle_test_body const *sphere_body, s_physlib_sphere_triangle_test_body const *triangle_body, s_physlib_contact_query_input const *input, float const *terms, s_physlib_sphere_triangle_test_contact *contact)
{
	s_physlib_sphere_triangle_test_shape const *sphere = sphere_body->shape;
	s_physlib_sphere_triangle_test_shape const *triangle = triangle_body->shape;
	__m128 const *centre = &sphere_body->placement->transform.position;
	s_physlib_sphere_triangle_test_point corners[k_physlib_triangle_corner_count];
	__m128 const *vertex = triangle->corners;
	s_physlib_sphere_triangle_test_point *corner = corners;
	for (int count = k_physlib_triangle_corner_count; count != 0; count--)
	{
		corner->set_transformed(&triangle_body->placement->transform, vertex);
		corner++;
		vertex++;
	}
	s_physlib_point_triangle_distance closest;
	int edge_or_vertex = physlib_triangle_get_point_distance(centre, &corners[0].value, terms, &closest);
	float const radii = sphere->radius + triangle->radius;
	if (radii + input->tolerance > closest.distance)
	{
		__m128 const single = _mm_set_ss(triangle->radius - closest.distance);
		__m128 const scale = _mm_shuffle_ps(single, single, k_shuffle_splat_x);
		s_physlib_sphere_triangle_test_point point;
		point = _mm_add_ps(*centre, _mm_mul_ps(scale, closest.normal));
		contact->normal = closest.normal;
		contact->point = point.value;
		contact->point.m128_f32[s_physlib_closest_hit::k_physlib_hit_distance_lane] = closest.distance - radii;
		return edge_or_vertex ? _physlib_sphere_triangle_edge_or_corner : _physlib_sphere_triangle_face;
	}
	return _physlib_sphere_triangle_miss;
}
