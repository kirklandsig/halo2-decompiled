// @flags /O2 /GL-
// The multisphere agent keeps each sphere's contact ID while it stays within tolerance of the
// triangle. Each update places the contact on the sphere's surface in world space.

#include "havok_timer_marks.h"
#include "havok_growable_array.h"
#include "havok_triangle_distance.h"
#include "havok_agent_queries.h"

struct c_query_transform
{
	__m128 axes[3];
	__m128 position;
};

// This applies the same local-to-world transformation as c_transformed_point::transform.
inline __m128 havok_multisphere_update_place_point(c_query_transform const *m, __m128 const *point)
{
	__m128 p = *point;
	__m128 z = _mm_add_ps(_mm_mul_ps(m->axes[2], _mm_shuffle_ps(p, p, 0xaa)), m->position);
	__m128 y = _mm_mul_ps(m->axes[1], _mm_shuffle_ps(p, p, 0x55));
	__m128 x = _mm_mul_ps(m->axes[0], _mm_shuffle_ps(p, p, 0x00));
	return _mm_add_ps(_mm_add_ps(x, y), z);
}

struct s_havok_multisphere_update_placement
{
	__m128 field_0;
	__m128 field_10;
	c_query_transform transform;
};

struct s_havok_multisphere_update_triangle
{
	void const *table;
	long field_4;
	long field_8;
	float radius;
	__m128 corners[3];
};

// The fourth component of each centre vector holds the sphere's radius.
struct s_havok_multisphere_update_shape
{
	void const *table;
	long field_4;
	long field_8;
	long count;
	__m128 spheres[8];
};

// The key identifies the part of the parent body used in this query.
struct s_havok_multisphere_update_body
{
	void const *shape;
	long key;
	s_havok_multisphere_update_placement const *placement;
	s_havok_multisphere_update_body const *parent;
};

struct s_havok_multisphere_update_input
{
	long field_0;
	long field_4;
	float tolerance;
};

// The fourth component of the contact point holds the signed separation. Overlap makes it negative.
struct s_havok_multisphere_kept_contact
{
	union
	{
		__m128 position;
		float position_and_distance[4];
	};
	__m128 normal;
	unsigned short id;
};

HAVOK_GROWABLE_ARRAY_ALIGNED(s_havok_multisphere_kept_contacts, s_havok_multisphere_kept_contact);

struct s_havok_multisphere_results
{
	s_havok_multisphere_kept_contacts *contacts;
};

class c_havok_multisphere_contact_owner
{
public:
	virtual void slot_0() {}
	virtual unsigned short add_contact(void const *a, void const *b, void const *input, s_havok_multisphere_kept_contact *contact) { return 0; }
	virtual void release_id(unsigned short id) {}
};

// The timed update reuses each ID until the surface separation reaches or exceeds the tolerance.
// If the manager returns 0xffff for a new contact, the update discards that contact.
// @retail 0x2f7c40
void c_havok_multisphere_update_view::havok_multisphere_triangle_agent_update(void const *a, void const *b, void const *input, void *collector)
{
	havok_timer_try_append("TtMultiSphereTri");
	s_havok_multisphere_update_body const *side_a = (s_havok_multisphere_update_body const *)a;
	s_havok_multisphere_update_body const *side_b = (s_havok_multisphere_update_body const *)b;
	s_havok_multisphere_update_shape const *spheres = (s_havok_multisphere_update_shape const *)side_a->shape;
	s_havok_multisphere_update_triangle const *triangle = (s_havok_multisphere_update_triangle const *)side_b->shape;
	__m128 corners[3];
	{
		c_query_transform const *frame = &side_b->placement->transform;
		__m128 const *corner = triangle->corners;
		__m128 *placed = corners;
		for (int count = 3; count != 0; count--)
		{
			*placed = havok_multisphere_update_place_point(frame, corner);
			placed++;
			corner++;
		}
	}
	long const sphere_count = spheres->count;
	__m128 const *first_sphere = spheres->spheres;
	__m128 centres[8];
	{
		c_query_transform const *frame = &side_a->placement->transform;
		__m128 const *sphere = first_sphere;
		__m128 *placed = centres;
		for (int i = sphere_count - 1; i >= 0; i--)
		{
			*placed = havok_multisphere_update_place_point(frame, sphere);
			placed++;
			sphere++;
		}
	}
	s_havok_multisphere_results *results = (s_havok_multisphere_results *)collector;
	__m128 const *centre = centres;
	results->contacts->ensure_capacity(results->contacts->size + sphere_count);
	__m128 const *sphere = first_sphere;
	for (int i = sphere_count - 1; i >= 0; i--)
	{
		float const radius = sphere->m128_f32[3];
		float const radii = radius + triangle->radius;
		s_havok_point_triangle_distance closest;
		havok_triangle_get_point_distance(centre, corners, terms, &closest);
		if (radii + ((s_havok_multisphere_update_input const *)input)->tolerance > closest.distance)
		{
			s_havok_multisphere_kept_contacts *contacts = results->contacts;
			int const index = contacts->size;
			contacts->size = index + 1;
			s_havok_multisphere_kept_contact *contact = &contacts->data[index];
			__m128 const single = _mm_set_ss(-radius);
			__m128 const scale = _mm_shuffle_ps(single, single, 0);
			contact->position = _mm_add_ps(*centre, _mm_mul_ps(scale, closest.normal));
			contact->normal = closest.normal;
			contact->position_and_distance[3] = closest.distance - radii;
			// The sphere pointers advance while the contact ID slots run in reverse order.
			unsigned short held = ids[i];
			if (held == 0xffff)
			{
				held = owner->add_contact(a, b, input, contact);
				ids[i] = held;
			}
			if (held != 0xffff)
			{
				contact->id = held;
			}
			else
			{
				results->contacts->size--;
			}
		}
		else
		{
			unsigned short const held = ids[i];
			if (held != 0xffff)
			{
				owner->release_id(held);
				ids[i] = 0xffff;
			}
		}
		centre++;
		sphere++;
	}
	havok_timer_try_append("Et");
}
