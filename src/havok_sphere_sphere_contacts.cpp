// @flags /O2 /GL-
// Havok (third-party physics library): the contact between two spheres,
// bracketed by two marks in the timing stream: when their centres are closer
// than the sum of their radii and a tolerance, a contact point halfway
// between their surfaces along the line of centres, its normal and distance,
// kept under an id the owner hands out once; otherwise the id is handed back.
#include "sphere_pair_agent.h"
#include "havok_timer_marks.h"
#include "havok_growable_array.h"
#include <xmmintrin.h>
#include <math.h>

// the direction used when the centres coincide
extern __declspec(align(16)) const float g_havok_identity_transform[16];

struct s_havok_sphere_update_shape
{
	char unknown0[0xc];
	float radius;
};

struct s_havok_sphere_update_motion
{
	char unknown0[0x50];
	__m128 position;
};

struct s_havok_sphere_update_body
{
	s_havok_sphere_update_shape const *shape;
	long key;
	s_havok_sphere_update_motion const *motion;
};

struct s_havok_sphere_update_input
{
	char unknown0[8];
	float tolerance;
};

// a contact: its point, with the distance in the fourth lane, its normal, and
// its id
struct s_havok_sphere_kept_contact
{
	union
	{
		__m128 position;
		float position_and_distance[4];
	};
	__m128 normal;
	unsigned short id;
};

ELEMENTS_2D91D0_ALIGNED(s_havok_sphere_kept_contacts, s_havok_sphere_kept_contact);

struct s_havok_sphere_update_results
{
	s_havok_sphere_kept_contacts *contacts;
};





// @retail 0x2efe60
void c_havok_sphere_pair_agent::process_contacts(s_havok_sphere_update_body const *a, s_havok_sphere_update_body const *b, s_havok_sphere_update_input const *input, s_havok_sphere_update_results *results)
{
	havok_timer_try_append("TtSphereSphere");
	s_havok_sphere_update_shape const *a_shape = a->shape;
	s_havok_sphere_update_shape const *b_shape = b->shape;
	__m128 const &a_position = a->motion->position;
	__m128 const &b_position = b->motion->position;
	__m128 offset = _mm_sub_ps(a_position, b_position);
	__m128 squares = _mm_mul_ps(offset, offset);
	float distance_squared;
	_mm_store_ss(&distance_squared, _mm_add_ss(_mm_shuffle_ps(squares, squares, 0xaa), _mm_add_ss(_mm_shuffle_ps(squares, squares, 0x55), squares)));
	float const radius = input->tolerance + b_shape->radius + a_shape->radius;
	if (distance_squared < radius * radius)
	{
		s_havok_sphere_kept_contact &contact = results->contacts->next_slot();
		float distance;
		if (distance_squared > 0.0f)
		{
			float inverse = 1.0f / (float)sqrt(distance_squared);
			__m128 scale = _mm_set_ss(inverse);
			contact.normal = _mm_mul_ps(_mm_shuffle_ps(scale, scale, 0), offset);
			distance = distance_squared * inverse - (a_shape->radius + b_shape->radius);
		}
		else
		{
			contact.normal = *(__m128 const *)g_havok_identity_transform;
			distance = -(a_shape->radius + b_shape->radius);
		}
		__m128 along = _mm_set_ss(distance * 0.5f + b_shape->radius);
		contact.position = _mm_add_ps(b_position, _mm_mul_ps(_mm_shuffle_ps(along, along, 0), contact.normal));
		contact.position_and_distance[3] = distance;
		if (id == 0xffff)
		{
			id = owner->add_contact(a, b, input, &contact);
		}
		if (id != 0xffff)
		{
			contact.id = id;
		}
		else
		{
			results->contacts->size--;
		}
	}
	else
	{
		unsigned short held = id;
		if (held != 0xffff)
		{
			owner->release_id(held);
			id = 0xffff;
		}
	}
	havok_timer_try_append("Et");
}
