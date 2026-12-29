// @flags /O2 /GL-
// The agent for a multisphere (up to eight spheres in one shape) and a triangle keeps each sphere's contact ID
// while the sphere stays within tolerance of the triangle. Each update places the contact on the sphere's surface
// in world space. The distance test uses the agent's four cached terms. Three turn a point into weights for
// the triangle's corners, and the fourth scales the face normal to unit length.
// The function is a member of c_physlib_multisphere_update_view in physlib_agent_queries.h, a view of the agent with
// the terms, the contact IDs and owner, which is the contact manager of the pair.

#include "physlib_shape_type_names.h"
#include "physlib_timer_marks.h"
#include "physlib_multisphere_query.h"
#include "physlib_closest_hit_collector.h"
#include "physlib_growable_array.h"
#include "physlib_triangle_distance.h"
#include "physlib_agent_queries.h"
#include "physlib_multisphere_triangle_geometry.h"

// Moves a local point into world space. Each shuffle copies one coordinate to all four components.
// Only x, y and z enter the transform. The radius stays in the original sphere vector.
inline __m128 physlib_multisphere_update_place_point(c_query_transform const *transform, __m128 const *point)
{
	__m128 local_point = *point;
	__m128 z = _mm_add_ps(_mm_mul_ps(transform->axes[2], _mm_shuffle_ps(local_point, local_point, k_physlib_splat_z)), transform->position);
	__m128 y = _mm_mul_ps(transform->axes[1], _mm_shuffle_ps(local_point, local_point, k_physlib_splat_y));
	__m128 x = _mm_mul_ps(transform->axes[0], _mm_shuffle_ps(local_point, local_point, k_physlib_splat_x));
	return _mm_add_ps(_mm_add_ps(x, y), z);
}

// A contact between one sphere and the triangle, as the update adds it to the output.
// The fourth component of the contact point holds the signed separation. Overlap makes it negative.
struct s_physlib_multisphere_kept_contact
{
	union
	{
		__m128 position;
		float position_and_distance[k_physlib_matrix_lane_count];
	};
	__m128 normal;
	unsigned short id;
};

PHYSLIB_GROWABLE_ARRAY_ALIGNED(s_physlib_multisphere_kept_contacts, s_physlib_multisphere_kept_contact);

// The shared output of a collision step. It starts with a pointer to the growable contact array.
struct s_physlib_multisphere_results
{
	s_physlib_multisphere_kept_contacts *contacts;
};

// The pair's contact manager assigns IDs and takes them back when contacts are lost.
class c_physlib_multisphere_contact_owner
{
public:
	virtual void destroy(unsigned int flags) {}
	virtual unsigned short add_contact(void const *multisphere_body, void const *triangle_body, void const *input, s_physlib_multisphere_kept_contact *contact) { return 0; }
	virtual void release_id(unsigned short id) {}
};

// Updates each sphere's contact with the triangle, keeping its ID until the surface separation reaches
// or exceeds the tolerance. If the manager cannot assign an ID for a new contact, the update discards it.
// @retail 0x2f7c40
void c_physlib_multisphere_update_view::physlib_multisphere_triangle_agent_update(void const *multisphere_body, void const *triangle_body, void const *input, void *collision_output)
{
	physlib_timer_try_append("TtMultiSphereTri");
	// The dispatcher supplies untyped bodies in multisphere, triangle order.
	s_physlib_multisphere_query_body const *multisphere_side =
		(s_physlib_multisphere_query_body const *)multisphere_body;
	s_physlib_multisphere_query_body const *triangle_side = (s_physlib_multisphere_query_body const *)triangle_body;
	s_physlib_multisphere_query_shape const *spheres =
		(s_physlib_multisphere_query_shape const *)multisphere_side->shape;
	s_physlib_multisphere_query_triangle const *triangle = (s_physlib_multisphere_query_triangle const *)triangle_side->shape;

	// Transform the triangle corners into world space.
	__m128 corners[k_physlib_triangle_corner_count];
	{
		c_query_transform const *frame = &triangle_side->placement->transform;
		__m128 const *corner = triangle->corners;
		__m128 *placed = corners;
		for (int count = k_physlib_triangle_corner_count; count != 0; count--)
		{
			*placed = physlib_multisphere_update_place_point(frame, corner);
			placed++;
			corner++;
		}
	}

	// Transform each sphere center into world space.
	long const sphere_count = spheres->count;
	__m128 const *first_sphere = spheres->spheres;
	__m128 centres[k_physlib_multisphere_capacity];
	{
		c_query_transform const *frame = &multisphere_side->placement->transform;
		__m128 const *sphere = first_sphere;
		__m128 *placed = centres;
		for (int i = sphere_count - 1; i >= 0; i--)
		{
			*placed = physlib_multisphere_update_place_point(frame, sphere);
			placed++;
			sphere++;
		}
	}

	// Each sphere can add at most one point to the shared output.
	s_physlib_multisphere_results *results = (s_physlib_multisphere_results *)collision_output;
	__m128 const *centre = centres;
	results->contacts->ensure_capacity(results->contacts->size + sphere_count);
	__m128 const *sphere = first_sphere;
	for (int i = sphere_count - 1; i >= 0; i--)
	{
		float const radius = sphere->m128_f32[k_physlib_sphere_radius_lane];
		float const radii = radius + triangle->radius;
		s_physlib_point_triangle_distance closest;
		physlib_triangle_get_point_distance(centre, corners, terms, &closest);
		if (radii + ((s_physlib_contact_query_input const *)input)->tolerance > closest.distance)
		{
			// Place the contact on the sphere surface and acquire or reuse its ID.
			s_physlib_multisphere_kept_contacts *contacts = results->contacts;
			int const index = contacts->size;
			contacts->size = index + 1;
			s_physlib_multisphere_kept_contact *contact = &contacts->data[index];
			__m128 const negative_radius = _mm_set_ss(-radius);
			__m128 const scale = _mm_shuffle_ps(negative_radius, negative_radius, k_physlib_splat_x);
			contact->position = _mm_add_ps(*centre, _mm_mul_ps(scale, closest.normal));
			contact->normal = closest.normal;
			contact->position_and_distance[s_physlib_closest_hit::k_physlib_hit_distance_lane] = closest.distance -
				radii;

			// The first sphere uses ID slot sphere_count - 1 and the last uses slot zero.
			unsigned short held = contact_ids[i];
			if (held == k_physlib_contact_id_none)
			{
				held = owner->add_contact(multisphere_body, triangle_body, input, contact);
				contact_ids[i] = held;
			}
			if (held != k_physlib_contact_id_none)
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
			unsigned short const held = contact_ids[i];
			if (held != k_physlib_contact_id_none)
			{
				owner->release_id(held);
				contact_ids[i] = k_physlib_contact_id_none;
			}
		}
		centre++;
		sphere++;
	}
	physlib_timer_try_append("Et");
}
