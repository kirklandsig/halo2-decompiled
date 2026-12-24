// @flags /O2 /GL- /GX
// Havok (third-party physics library): creating the object kept for a pair
// of shapes one of which is a triangle, holding the terms that solve for a
// point's weights in the triangle's plane, either way round.
#include <xmmintrin.h>
#include "havok_transform_agent.h"
#include "havok_triangle_distance.h"
#include "havok_sphere_triangle.h"

// Creates the agent of a sphere and a triangle and works out the projection terms of the triangle.
// @retail 0x2f0e70
c_havok_sphere_triangle_agent *__cdecl havok_sphere_triangle_agent_create(s_havok_transform_agent_side const *description, s_havok_sphere_query_triangle const **other, s_havok_transform_factory_table **dispatcher, long arg_3)
{
	return new c_havok_sphere_triangle_agent(other, arg_3);
}

// Creates the agent of a triangle and a sphere, in that order.
// @retail 0x2f0ef0
c_havok_triangle_sphere_agent *__cdecl havok_triangle_sphere_agent_create(s_havok_sphere_query_triangle const **description, c_havok_transform_type_view **other, s_havok_transform_factory_table **dispatcher, long arg_3)
{
	return new c_havok_triangle_sphere_agent(description, arg_3);
}

// a shape with a radius: a sphere, or a triangle whose corners follow
struct s_havok_sphere_triangle_test_shape
{
	char unknown0[0xc];
	float radius;
	__m128 corners[3];
};

struct s_havok_sphere_triangle_test_transform
{
	__m128 axes[3];
	__m128 position;
};

// where a body sits: two vectors, then its transform
struct s_havok_sphere_triangle_test_placement
{
	__m128 field_0;
	__m128 field_10;
	s_havok_sphere_triangle_test_transform transform;
};

// a point placed by a transform
struct s_havok_sphere_triangle_test_point
{
	__m128 value;

	s_havok_sphere_triangle_test_point &operator=(__m128 const &point)
	{
		value = point;
		return *this;
	}

	void set_transformed(s_havok_sphere_triangle_test_transform const *transform, __m128 const *point)
	{
		__m128 p = *point;
		__m128 z = _mm_add_ps(_mm_mul_ps(transform->axes[2], _mm_shuffle_ps(p, p, 0xaa)), transform->position);
		__m128 y = _mm_mul_ps(transform->axes[1], _mm_shuffle_ps(p, p, 0x55));
		__m128 x = _mm_mul_ps(transform->axes[0], _mm_shuffle_ps(p, p, 0x00));
		value = _mm_add_ps(_mm_add_ps(x, y), z);
	}
};

// one side of a query: a shape, a key, where it sits, and its parent side
struct s_havok_sphere_triangle_test_body
{
	s_havok_sphere_triangle_test_shape const *shape;
	long key;
	s_havok_sphere_triangle_test_placement const *placement;
	s_havok_sphere_triangle_test_body const *parent;
};

struct s_havok_sphere_triangle_test_input
{
	long field_0;
	long field_4;
	float tolerance;
};

// a contact: its point, with the separation in the fourth lane, and its
// normal
struct s_havok_sphere_triangle_test_contact
{
	__m128 point;
	s_havok_sphere_triangle_test_point normal;
};

// the contact of a sphere with a triangle, the triangle's corners taken into
// world space: 0 when they are further apart than their radii and the
// tolerance, otherwise 1, or 2 for the triangle's other closest parts
// @retail 0x2f0f70
int __cdecl havok_sphere_triangle_get_contact(s_havok_sphere_triangle_test_body const *a, s_havok_sphere_triangle_test_body const *b, s_havok_sphere_triangle_test_input const *input, float const *terms, s_havok_sphere_triangle_test_contact *contact)
{
	s_havok_sphere_triangle_test_shape const *sphere = a->shape;
	s_havok_sphere_triangle_test_shape const *triangle = b->shape;
	__m128 const *centre = &a->placement->transform.position;
	s_havok_sphere_triangle_test_point corners[3];
	__m128 const *vertex = triangle->corners;
	s_havok_sphere_triangle_test_point *corner = corners;
	for (int count = 3; count != 0; count--)
	{
		corner->set_transformed(&b->placement->transform, vertex);
		corner++;
		vertex++;
	}
	s_havok_point_triangle_distance closest;
	int status = havok_triangle_get_point_distance(centre, &corners[0].value, terms, &closest);
	float const radii = sphere->radius + triangle->radius;
	if (radii + input->tolerance > closest.distance)
	{
		__m128 const single = _mm_set_ss(triangle->radius - closest.distance);
		__m128 const scale = _mm_shuffle_ps(single, single, 0);
		s_havok_sphere_triangle_test_point point;
		point = _mm_add_ps(*centre, _mm_mul_ps(scale, closest.normal));
		contact->normal = closest.normal;
		contact->point = point.value;
		contact->point.m128_f32[3] = closest.distance - radii;
		return status ? 2 : 1;
	}
	return 0;
}
