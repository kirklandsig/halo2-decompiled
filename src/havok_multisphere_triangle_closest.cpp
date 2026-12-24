// @flags /O2 /GL-
// The multisphere agent reports a point on the rounded triangle for each sphere within tolerance.
// It measures distances in world space using the triangle terms cached at creation.

#include "havok_multisphere_triangle.h"
#include "havok_timer_marks.h"
#include "havok_triangle_distance.h"

struct c_query_transform
{
	__m128 axes[3];
	__m128 position;
};

// This applies the same local-to-world transformation as c_transformed_point::transform.
__forceinline void __cdecl havok_multisphere_closest_place_points(c_query_transform const *m, __m128 *out, __m128 const *point, int count)
{
	while (--count >= 0)
	{
		__m128 p = *point;
		__m128 z = _mm_add_ps(_mm_mul_ps(m->axes[2], _mm_shuffle_ps(p, p, 0xaa)), m->position);
		__m128 y = _mm_mul_ps(m->axes[1], _mm_shuffle_ps(p, p, 0x55));
		__m128 x = _mm_mul_ps(m->axes[0], _mm_shuffle_ps(p, p, 0x00));
		*out = _mm_add_ps(_mm_add_ps(x, y), z);
		out++;
		point++;
	}
}

struct s_havok_multisphere_closest_placement
{
	__m128 field_0;
	__m128 field_10;
	c_query_transform transform;
};

struct s_havok_multisphere_closest_triangle
{
	void const *table;
	long field_4;
	long field_8;
	float radius;
	__m128 corners[3];
};

// The fourth component of each centre vector holds the sphere's radius.
struct s_havok_multisphere_closest_shape
{
	void const *table;
	long field_4;
	long field_8;
	long count;
	__m128 spheres[8];
};

// The key identifies the part of the parent body used in this query.
struct s_havok_multisphere_closest_body
{
	void const *shape;
	long key;
	s_havok_multisphere_closest_placement const *placement;
	s_havok_multisphere_closest_body const *parent;
};

struct s_havok_multisphere_closest_input
{
	long field_0;
	long field_4;
	float tolerance;
};

// The fourth component of the contact point holds the signed separation. Overlap makes it negative.
struct s_havok_multisphere_closest_contact
{
	__m128 point;
	__m128 normal;
	void const *a;
	void const *b;
};

class c_havok_multisphere_closest_collector
{
public:
	virtual void slot_0() {}
	virtual void add_contact(s_havok_multisphere_closest_contact const *contact) {}
};

// The query reports every sphere whose surface separation is below tolerance. The timer
// covers both the transforms and the distance tests.
// @retail 0x2f7f10
void c_havok_multisphere_triangle_agent::get_closest_points(void const *a, void const *b, void const *input, void *collector)
{
	havok_timer_try_append("TtMultiSphereTriangle");
	s_havok_multisphere_closest_body const *side_a = (s_havok_multisphere_closest_body const *)a;
	s_havok_multisphere_closest_body const *side_b = (s_havok_multisphere_closest_body const *)b;
	s_havok_multisphere_closest_shape const *spheres = (s_havok_multisphere_closest_shape const *)side_a->shape;
	s_havok_multisphere_closest_triangle const *triangle = (s_havok_multisphere_closest_triangle const *)side_b->shape;
	__m128 corners[3];
	havok_multisphere_closest_place_points(&side_b->placement->transform, corners, triangle->corners, 3);
	__m128 const *sphere_values = spheres->spheres;
	long const sphere_count = spheres->count;
	__m128 centres[8];
	havok_multisphere_closest_place_points(&side_a->placement->transform, centres, sphere_values, sphere_count);
	s_havok_multisphere_closest_contact contact;
	contact.a = a;
	contact.b = b;
	if (sphere_count > 0)
	{
		float const *triangle_terms = terms;
		__m128 const *centre = centres;
		__m128 const *sphere = sphere_values;
		for (int count = sphere_count; count > 0; count--)
		{
			float const radii = triangle->radius + sphere->m128_f32[3];
			s_havok_point_triangle_distance closest;
			havok_triangle_get_point_distance(centre, corners, triangle_terms, &closest);
			if (radii + ((s_havok_multisphere_closest_input const *)input)->tolerance > closest.distance)
			{
				__m128 const single = _mm_set_ss(triangle->radius - closest.distance);
				contact.point = _mm_add_ps(*centre, _mm_mul_ps(_mm_shuffle_ps(single, single, 0), closest.normal));
				contact.point.m128_f32[3] = closest.distance - radii;
				contact.normal = closest.normal;
				((c_havok_multisphere_closest_collector *)collector)->add_contact(&contact);
			}
			centre++;
			sphere++;
		}
	}
	havok_timer_try_append("Et");
}
