// @flags /O2 /GL-
// The sphere pair agent keeps one contact ID while the gap stays below the tolerance.
// It returns the ID to the owner as soon as the gap reaches that limit. The owner is the contact manager
// of the pair, which gives out the IDs.
#include "physlib_shuffle_orders.h"
#include "physlib_shape_type_names.h"
#include "sphere_pair_agent.h"
#include "physlib_timer_marks.h"
#include "physlib_growable_array.h"
#include <xmmintrin.h>
#include <math.h>

// The positive x axis supplies the normal when the centers coincide.
extern __declspec(align(16)) const float g_physlib_identity_transform[16];

// The fourth component of the position holds the signed gap between the surfaces.
struct s_physlib_sphere_kept_contact
{
	union
	{
		__m128 position;
		float position_and_distance[4];
	};
	__m128 normal;
	unsigned short id;
};

PHYSLIB_GROWABLE_ARRAY_ALIGNED(s_physlib_sphere_kept_contacts, s_physlib_sphere_kept_contact);

struct s_physlib_sphere_update_results
{
	s_physlib_sphere_kept_contacts *contacts;
};

// Adds the pair's contact to the results while the gap is below tolerance.
// The agent keeps the contact ID until the gap reaches that limit, then releases it.
// The contact lies halfway between the two surfaces along the line of centers.
// If the owner returns 0xffff for a new contact, the agent discards the result.
// @retail 0x2efe60
void c_physlib_sphere_pair_agent::process_contacts(s_physlib_sphere_contact_body const *first_body, s_physlib_sphere_contact_body const *second_body, s_physlib_contact_query_input const *input, s_physlib_sphere_update_results *results)
{
	physlib_timer_try_append("TtSphereSphere");
	s_physlib_sphere_contact_shape const *a_shape = first_body->shape;
	s_physlib_sphere_contact_shape const *b_shape = second_body->shape;
	__m128 const &a_position = first_body->motion->position;
	__m128 const &b_position = second_body->motion->position;
	__m128 offset = _mm_sub_ps(a_position, b_position);
	__m128 squares = _mm_mul_ps(offset, offset);
	float distance_squared;
	_mm_store_ss(&distance_squared, _mm_add_ss(_mm_shuffle_ps(squares, squares, k_shuffle_splat_z),
		_mm_add_ss(_mm_shuffle_ps(squares, squares, k_shuffle_splat_y), squares)));

	// A small gap can still count as contact.
	float const reach = input->tolerance + b_shape->radius + a_shape->radius;
	if (distance_squared < reach * reach)
	{
		s_physlib_sphere_kept_contact &contact = results->contacts->next_slot();
		float gap;
		// Distinct centers give the direction from the second to the first.
		if (distance_squared > 0.0f)
		{
			float inverse = 1.0f / (float)sqrt(distance_squared);
			__m128 scale = _mm_set_ss(inverse);
			contact.normal = _mm_mul_ps(_mm_shuffle_ps(scale, scale, k_shuffle_splat_x), offset);
			gap = distance_squared * inverse - (a_shape->radius + b_shape->radius);
		}
		else
		{
			contact.normal = *(__m128 const *)g_physlib_identity_transform;
			gap = -(a_shape->radius + b_shape->radius);
		}
		__m128 along = _mm_set_ss(gap * 0.5f + b_shape->radius);
		contact.position = _mm_add_ps(b_position, _mm_mul_ps(_mm_shuffle_ps(along, along, k_shuffle_splat_x), contact.normal));
		contact.position_and_distance[3] = gap;

		// The same ID follows the contact as the spheres move.
		if (unsigned_contact_id == k_physlib_contact_id_none)
		{
			unsigned_contact_id = owner->add_contact(first_body, second_body, input, &contact);
		}
		if (unsigned_contact_id != k_physlib_contact_id_none)
		{
			contact.id = unsigned_contact_id;
		}
		else
		{
			results->contacts->size--;
		}
	}
	else
	{
		unsigned short held = unsigned_contact_id;
		if (held != k_physlib_contact_id_none)
		{
			owner->release_id(held);
			unsigned_contact_id = k_physlib_contact_id_none;
		}
	}
	physlib_timer_try_append("Et");
}
