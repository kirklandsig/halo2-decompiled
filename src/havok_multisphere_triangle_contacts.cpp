// @flags /O2 /GL-
// The multisphere agent keeps each sphere's contact ID while it stays within tolerance of the
// triangle. Each update places the contact on the sphere's surface in world space.

#include "havok_timer_marks.h"
#include "havok_growable_array.h"
#include "havok_triangle_distance.h"
#include "havok_agent_queries.h"

enum
{
	k_triangle_corner_count = 3,
	k_multisphere_max_spheres = 8,
	k_havok_invalid_contact_id = 0xffff
};

struct c_query_transform
{
	__m128 axes[3];
	__m128 position;
};

// This applies the same local-to-world transformation as c_transformed_point::transform.
inline __m128 havok_multisphere_update_place_point(c_query_transform const *transform, __m128 const *point)
{
	__m128 local_point = *point;
	__m128 z = _mm_add_ps(_mm_mul_ps(transform->axes[2], _mm_shuffle_ps(local_point, local_point, 0xaa)), transform->position);
	__m128 y = _mm_mul_ps(transform->axes[1], _mm_shuffle_ps(local_point, local_point, 0x55));
	__m128 x = _mm_mul_ps(transform->axes[0], _mm_shuffle_ps(local_point, local_point, 0x00));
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
	__m128 corners[k_triangle_corner_count];
};

// The fourth component of each centre vector holds the sphere's radius.
struct s_havok_multisphere_update_shape
{
	void const *table;
	long field_4;
	long field_8;
	long count;
	__m128 spheres[k_multisphere_max_spheres];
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
// If the manager cannot assign an ID for a new contact, the update discards that contact.
// @retail 0x2f7c40
void c_havok_multisphere_update_view::havok_multisphere_triangle_agent_update(void const *multisphere_body, void const *triangle_body, void const *input, void *collector)
{
	havok_timer_try_append("TtMultiSphereTri");
	s_havok_multisphere_update_body const *multisphere_side = (s_havok_multisphere_update_body const *)multisphere_body;
	s_havok_multisphere_update_body const *triangle_side = (s_havok_multisphere_update_body const *)triangle_body;
	s_havok_multisphere_update_shape const *spheres = (s_havok_multisphere_update_shape const *)multisphere_side->shape;
	s_havok_multisphere_update_triangle const *triangle = (s_havok_multisphere_update_triangle const *)triangle_side->shape;

	// Transform the triangle corners into world space.
	__m128 corners[k_triangle_corner_count];
	{
		c_query_transform const *frame = &triangle_side->placement->transform;
		__m128 const *corner = triangle->corners;
		__m128 *placed = corners;
		for (int count = k_triangle_corner_count; count != 0; count--)
		{
			*placed = havok_multisphere_update_place_point(frame, corner);
			placed++;
			corner++;
		}
	}

	// Transform each sphere centre into world space.
	long const sphere_count = spheres->count;
	__m128 const *first_sphere = spheres->spheres;
	__m128 centres[k_multisphere_max_spheres];
	{
		c_query_transform const *frame = &multisphere_side->placement->transform;
		__m128 const *sphere = first_sphere;
		__m128 *placed = centres;
		for (int i = sphere_count - 1; i >= 0; i--)
		{
			*placed = havok_multisphere_update_place_point(frame, sphere);
			placed++;
			sphere++;
		}
	}

	// Reserve room for one contact per sphere and update each sphere against the triangle.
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
			// Place the contact on the sphere surface and acquire or reuse its ID.
			s_havok_multisphere_kept_contacts *contacts = results->contacts;
			int const index = contacts->size;
			contacts->size = index + 1;
			s_havok_multisphere_kept_contact *contact = &contacts->data[index];
			__m128 const negative_radius = _mm_set_ss(-radius);
			__m128 const scale = _mm_shuffle_ps(negative_radius, negative_radius, 0);
			contact->position = _mm_add_ps(*centre, _mm_mul_ps(scale, closest.normal));
			contact->normal = closest.normal;
			contact->position_and_distance[3] = closest.distance - radii;
			// The sphere pointers advance while the contact ID slots run in reverse order.
			unsigned short held = ids[i];
			if (held == k_havok_invalid_contact_id)
			{
				held = owner->add_contact(multisphere_body, triangle_body, input, contact);
				ids[i] = held;
			}
			if (held != k_havok_invalid_contact_id)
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
			// Release any contact ID kept from the previous update.
			unsigned short const held = ids[i];
			if (held != k_havok_invalid_contact_id)
			{
				owner->release_id(held);
				ids[i] = k_havok_invalid_contact_id;
			}
		}
		centre++;
		sphere++;
	}
	havok_timer_try_append("Et");
}
