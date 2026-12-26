// @flags /O2 /GL-
// The multisphere agent reports a point on the rounded triangle for each sphere within tolerance.
// It measures distances in world space using the triangle terms cached at creation.

#include "havok_multisphere_triangle.h"
#include "havok_timer_marks.h"
#include "havok_triangle_distance.h"

enum
{
	k_triangle_corner_count = 3,
	k_multisphere_max_spheres = 8
};

struct c_query_transform
{
	__m128 axes[3];
	__m128 position;
};

// This applies the same local-to-world transformation as c_transformed_point::transform.
__forceinline void __cdecl havok_multisphere_closest_place_points(c_query_transform const *transform, __m128 *out, __m128 const *point, int count)
{
	while (--count >= 0)
	{
		__m128 local_point = *point;
		__m128 z = _mm_add_ps(
			_mm_mul_ps(transform->axes[2], _mm_shuffle_ps(local_point, local_point, 0xaa)),
			transform->position);
		__m128 y = _mm_mul_ps(transform->axes[1], _mm_shuffle_ps(local_point, local_point, 0x55));
		__m128 x = _mm_mul_ps(transform->axes[0], _mm_shuffle_ps(local_point, local_point, 0x00));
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
	__m128 corners[k_triangle_corner_count];
};

// The fourth component of each centre vector holds the sphere's radius.
struct s_havok_multisphere_closest_shape
{
	void const *table;
	long field_4;
	long field_8;
	long count;
	__m128 spheres[k_multisphere_max_spheres];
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

// The cached terms depend on edge lengths, dot products and area, which survive the rigid transform.
// The query reports every sphere whose surface separation is strictly below tolerance.
// @retail 0x2f7f10
void c_havok_multisphere_triangle_agent::get_closest_points(void const *multisphere_body, void const *triangle_body, void const *input, void *collector)
{
	havok_timer_try_append("TtMultiSphereTriangle");
	s_havok_multisphere_closest_body const *multisphere_side = (s_havok_multisphere_closest_body const *)multisphere_body;
	s_havok_multisphere_closest_body const *triangle_side = (s_havok_multisphere_closest_body const *)triangle_body;
	s_havok_multisphere_closest_shape const *spheres = (s_havok_multisphere_closest_shape const *)multisphere_side->shape;
	s_havok_multisphere_closest_triangle const *triangle = (s_havok_multisphere_closest_triangle const *)triangle_side->shape;
	__m128 corners[k_triangle_corner_count];
	havok_multisphere_closest_place_points(&triangle_side->placement->transform,
		corners, triangle->corners, k_triangle_corner_count);
	__m128 const *sphere_values = spheres->spheres;
	long const sphere_count = spheres->count;
	__m128 centres[k_multisphere_max_spheres];
	havok_multisphere_closest_place_points(&multisphere_side->placement->transform, centres, sphere_values, sphere_count);
	s_havok_multisphere_closest_contact contact;
	contact.a = multisphere_body;
	contact.b = triangle_body;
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
				// The normal points towards the sphere centre. Step back to the triangle, then out by its radius.
				__m128 const contact_offset = _mm_set_ss(triangle->radius - closest.distance);
				contact.point = _mm_add_ps(*centre,
					_mm_mul_ps(_mm_shuffle_ps(contact_offset, contact_offset, 0), closest.normal));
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
