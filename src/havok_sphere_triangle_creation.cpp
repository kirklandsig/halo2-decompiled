// @flags /O2 /GL- /GX
// Creates the collision agents for a sphere and a triangle in either order, and tests such a pair for a contact.
// Each agent caches the barycentric terms for projecting the sphere center onto the triangle.
// These terms give the weights of the three corners at the projected point.
// The contact test is havok_sphere_triangle_get_contact. The sphere welder (havok_sphere_contact_welding.cpp)
// updates a sphere against a collection of shapes. It calls the test separately for each triangle
// so it can discard edge and corner hits that duplicate a contact at the same or a smaller distance.
#include <xmmintrin.h>
#include "havok_shuffle_orders.h"
#include "havok_closest_hit_collector.h"
#include "havok_transform_agent.h"
#include "havok_triangle_distance.h"
#include "havok_sphere_triangle.h"
#include "havok_sphere_triangle_creation.h"

// Creates the sphere-first agent with no contact yet. Only the triangle and contact owner matter.
// The dispatcher passes the triangle body, whose first field is the shape pointer.
// @retail 0x2f0e70
c_havok_sphere_triangle_agent *__cdecl havok_sphere_triangle_agent_create(s_havok_transform_agent_side const *sphere_body, s_havok_sphere_query_triangle const **triangle_body, s_havok_transform_factory_table **collision_input, long contact_owner)
{
	return new c_havok_sphere_triangle_agent(triangle_body, contact_owner);
}

// Creates the triangle-first agent, which reverses the sphere-first results.
// @retail 0x2f0ef0
c_havok_triangle_sphere_agent *__cdecl havok_triangle_sphere_agent_create(s_havok_sphere_query_triangle const **triangle_body, c_havok_shape_type_view **sphere_body, s_havok_transform_factory_table **collision_input, long contact_owner)
{
	return new c_havok_triangle_sphere_agent(triangle_body, contact_owner);
}

struct s_havok_sphere_triangle_test_point
{
	__m128 value;

	s_havok_sphere_triangle_test_point &operator=(__m128 const &point)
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
struct s_havok_sphere_triangle_test_contact
{
	__m128 point;
	s_havok_sphere_triangle_test_point normal;
};

// Finds the contact of a sphere with a rounded triangle and classifies the hit.
// A rounded triangle extends by its own radius in every direction. The point lies on that outer surface.
// The test returns 0 when separation reaches or exceeds the tolerance.
// A contact returns 1 if all three corner weights of the projected point exceed -0.001.
// This lets a point just beyond an edge count as a face hit. Other contacts return 2 for an edge or corner.
// The normal faces the sphere's center. At zero face distance the corner order sets its direction.
// @retail 0x2f0f70
int __cdecl havok_sphere_triangle_get_contact(s_havok_sphere_triangle_test_body const *sphere_body, s_havok_sphere_triangle_test_body const *triangle_body, s_havok_contact_query_input const *input, float const *terms, s_havok_sphere_triangle_test_contact *contact)
{
	s_havok_sphere_triangle_test_shape const *sphere = sphere_body->shape;
	s_havok_sphere_triangle_test_shape const *triangle = triangle_body->shape;
	__m128 const *centre = &sphere_body->placement->transform.position;
	s_havok_sphere_triangle_test_point corners[k_havok_triangle_corner_count];
	__m128 const *vertex = triangle->corners;
	s_havok_sphere_triangle_test_point *corner = corners;
	for (int count = k_havok_triangle_corner_count; count != 0; count--)
	{
		corner->set_transformed(&triangle_body->placement->transform, vertex);
		corner++;
		vertex++;
	}
	s_havok_point_triangle_distance closest;
	int edge_or_vertex = havok_triangle_get_point_distance(centre, &corners[0].value, terms, &closest);
	float const radii = sphere->radius + triangle->radius;
	if (radii + input->tolerance > closest.distance)
	{
		__m128 const single = _mm_set_ss(triangle->radius - closest.distance);
		__m128 const scale = _mm_shuffle_ps(single, single, k_shuffle_splat_x);
		s_havok_sphere_triangle_test_point point;
		point = _mm_add_ps(*centre, _mm_mul_ps(scale, closest.normal));
		contact->normal = closest.normal;
		contact->point = point.value;
		contact->point.m128_f32[s_havok_closest_hit::k_havok_hit_distance_lane] = closest.distance - radii;
		return edge_or_vertex ? _havok_sphere_triangle_edge_or_corner : _havok_sphere_triangle_face;
	}
	return _havok_sphere_triangle_miss;
}
