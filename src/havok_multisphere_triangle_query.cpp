// @flags /O2 /GL-
// This query finds contacts between a multisphere and a triangle without a collision agent.
// It computes the triangle's barycentric terms once and tests all sphere centres in world space.

#include "havok_timer_marks.h"
#include "havok_triangle_distance.h"
#include "havok_multisphere_triangle_query.h"
#include "havok_triangle_distance_queries.h"

enum
{
	k_triangle_corner_count = 3,
	k_triangle_barycentric_term_count = 4,
	k_multisphere_max_spheres = 8
};

struct c_query_transform
{
	__m128 axes[3];
	__m128 position;
};

// This applies the same local-to-world transformation as c_transformed_point::transform.
__forceinline void __cdecl havok_multisphere_query_place_points(c_query_transform const *transform, __m128 *out, __m128 const *point, int count)
{
	while (--count >= 0)
	{
		__m128 local_point = *point;
		__m128 z = _mm_add_ps(_mm_mul_ps(transform->axes[2], _mm_shuffle_ps(local_point, local_point, 0xaa)), transform->position);
		__m128 y = _mm_mul_ps(transform->axes[1], _mm_shuffle_ps(local_point, local_point, 0x55));
		__m128 x = _mm_mul_ps(transform->axes[0], _mm_shuffle_ps(local_point, local_point, 0x00));
		*out = _mm_add_ps(_mm_add_ps(x, y), z);
		out++;
		point++;
	}
}

struct s_havok_multisphere_query_placement
{
	__m128 field_0;
	__m128 field_10;
	c_query_transform transform;
};

struct s_havok_multisphere_query_triangle
{
	void const *table;
	long field_4;
	long field_8;
	float radius;
	__m128 corners[k_triangle_corner_count];
};

// The fourth component of each centre vector holds the sphere's radius.
struct s_havok_multisphere_query_shape
{
	void const *table;
	long field_4;
	long field_8;
	long count;
	__m128 spheres[k_multisphere_max_spheres];
};

// The key identifies the part of the parent body used in this query.
struct s_havok_multisphere_query_body
{
	void const *shape;
	long key;
	s_havok_multisphere_query_placement const *placement;
	s_havok_multisphere_query_body const *parent;
};

struct s_havok_multisphere_query_input
{
	long field_0;
	long field_4;
	float tolerance;
};

// The fourth component of the contact point holds the signed separation. Overlap makes it negative.
struct s_havok_multisphere_query_contact
{
	__m128 point;
	__m128 normal;
	void const *a;
	void const *b;
};

class c_havok_multisphere_query_collector
{
public:
	virtual void slot_0() {}
	virtual void add_contact(s_havok_multisphere_query_contact const *contact) {}
};

// The timed query reports a point on the rounded triangle for every sphere whose surface
// separation is below tolerance.
// @retail 0x2f8110
void __cdecl havok_multisphere_triangle_closest_points(void const *multisphere_body, void const *triangle_body, void const *input, void *collector)
{
	havok_timer_try_append("TtMultiSphereTriangle");
	s_havok_multisphere_query_body const *multisphere_side = (s_havok_multisphere_query_body const *)multisphere_body;
	s_havok_multisphere_query_body const *triangle_side = (s_havok_multisphere_query_body const *)triangle_body;
	s_havok_multisphere_query_shape const *spheres = (s_havok_multisphere_query_shape const *)multisphere_side->shape;
	s_havok_multisphere_query_triangle const *triangle = (s_havok_multisphere_query_triangle const *)triangle_side->shape;
	__m128 corners[k_triangle_corner_count];
	havok_multisphere_query_place_points(&triangle_side->placement->transform, corners,
		triangle->corners, k_triangle_corner_count);
	long const sphere_count = spheres->count;
	__m128 const *sphere_values = spheres->spheres;
	__m128 centres[k_multisphere_max_spheres];
	havok_multisphere_query_place_points(&multisphere_side->placement->transform, centres, sphere_values, sphere_count);
	float terms[k_triangle_barycentric_term_count];
	s_havok_multisphere_query_contact contact;
	contact.a = multisphere_body;
	contact.b = triangle_body;
	// The local corners give the same edge lengths, dot product and area as the placed corners.
	havok_triangle_prepare_barycentric_terms(triangle->corners, terms);

	if (sphere_count > 0)
	{
		__m128 const *centre = centres;
		__m128 const *sphere = sphere_values;
		for (int count = sphere_count; count > 0; count--)
		{
			float const radii = sphere->m128_f32[3] + triangle->radius;
			s_havok_point_triangle_distance closest;
			havok_triangle_get_point_distance(centre, corners, terms, &closest);
			if (radii + ((s_havok_multisphere_query_input const *)input)->tolerance > closest.distance)
			{
				__m128 const contact_offset = _mm_set_ss(triangle->radius - closest.distance);
				__m128 const scale = _mm_shuffle_ps(contact_offset, contact_offset, 0);
				contact.point = _mm_add_ps(*centre, _mm_mul_ps(scale, closest.normal));
				contact.point.m128_f32[3] = closest.distance - radii;
				contact.normal = closest.normal;
				((c_havok_multisphere_query_collector *)collector)->add_contact(&contact);
			}
			centre++;
			sphere++;
		}
	}
	havok_timer_try_append("Et");
}
