// @flags /O2 /GL-
// The physics library keeps an agent for two spheres that may touch. This file makes the agent and has the
// query for the closest points of two spheres, once for a pair with an agent and once without.
// The query reports a point on the second sphere when the gap between
// the surfaces is less than the tolerance. The normal points towards the first sphere.
#include "physlib_shuffle_orders.h"
#include "physlib_referenced_objects.h"
#include "physlib_timer_marks.h"
#include <math.h>
#include <xmmintrin.h>

#include "sphere_pair_agent.h"
#include "physlib_sphere_sphere_closest.h"

// Makes the agent for two spheres. It starts without a contact ID.
// @retail 0x2ef970
c_physlib_sphere_pair_agent *__cdecl physlib_sphere_sphere_agent_create(long first_side, long second_side, long collision_input, long contact_manager)
{
	return new c_physlib_sphere_pair_agent(contact_manager);
}

extern __declspec(align(16)) const float g_physlib_identity_transform[16];

inline __m128 physlib_sphere_pair_splat(float value)
{
	__m128 const single = _mm_set_ss(value);
	return _mm_shuffle_ps(single, single, k_shuffle_splat_x);
}

// The point's fourth component holds the signed gap. Negative values indicate overlap.
struct s_physlib_sphere_contact_point
{
	__m128 point;
	__m128 normal;
	s_physlib_sphere_contact_body const *a;
	s_physlib_sphere_contact_body const *b;

	s_physlib_sphere_contact_point(s_physlib_sphere_contact_body const *a_, s_physlib_sphere_contact_body const *b_) : a(a_), b(b_) {}
};

class c_physlib_sphere_contact_collector
{
public:
	virtual void destructor_slot() {}
	virtual void add_contact(s_physlib_sphere_contact_point const *contact) {}
};

// Finds the contact point of two spheres, or returns false if they are too far apart.
// Comparing squared distances skips the square root for pairs outside the tolerance.
// The first axis of the identity transform supplies the normal when the centers coincide.
static __forceinline bool __cdecl physlib_sphere_sphere_get_contact(s_physlib_sphere_contact_body const *a, s_physlib_sphere_contact_body const *b, s_physlib_contact_query_input const *input, s_physlib_sphere_contact_point &contact)
{
	s_physlib_sphere_contact_shape const *sphere_a = a->shape;
	s_physlib_sphere_contact_shape const *sphere_b = b->shape;
	__m128 const &position_a = a->motion->position;
	__m128 const &position_b = b->motion->position;
	__m128 const offset = _mm_sub_ps(position_a, position_b);
	__m128 const squares = _mm_mul_ps(offset, offset);
	float distance_squared;
	_mm_store_ss(&distance_squared, _mm_add_ss(_mm_shuffle_ps(squares, squares, k_shuffle_splat_z),
		_mm_add_ss(_mm_shuffle_ps(squares, squares, k_shuffle_splat_y), squares)));
	float const reach = input->tolerance + sphere_b->radius + sphere_a->radius;
	if (distance_squared < reach * reach)
	{
		float distance;
		if (distance_squared > 0.0f)
		{
			float inverse = 1.0f / (float)sqrt(distance_squared);
			contact.normal = _mm_mul_ps(physlib_sphere_pair_splat(inverse), offset);
			distance = distance_squared * inverse;
		}
		else
		{
			distance = 0.0f;
			contact.normal = *(__m128 const *)g_physlib_identity_transform;
		}
		float const radius_a = sphere_a->radius;
		float const radius_b = sphere_b->radius;
		distance -= radius_a + radius_b;
		contact.point = _mm_add_ps(position_b, _mm_mul_ps(physlib_sphere_pair_splat(sphere_b->radius), contact.normal));
		contact.point.m128_f32[3] = distance;
		return true;
	}
	return false;
}

// Reports a point on the second sphere to the collector when the agent finds
// that the gap between the surfaces is below tolerance.
// @retail 0x2ef9a0
void c_physlib_sphere_pair_agent::get_closest_points(s_physlib_sphere_contact_body const *first_body, s_physlib_sphere_contact_body const *second_body, s_physlib_contact_query_input const *input, c_physlib_sphere_contact_collector *collector)
{
	physlib_timer_try_append("TtSphereSphere");
	s_physlib_sphere_contact_point contact(first_body, second_body);
	if (physlib_sphere_sphere_get_contact(first_body, second_body, input, contact))
	{
		collector->add_contact(&contact);
	}
	physlib_timer_try_append("Et");
}

// Reports a point on the second sphere when the gap between the surfaces is
// below tolerance. This query needs no agent.
// @retail 0x2efb10
void __cdecl physlib_sphere_sphere_closest_points(s_physlib_sphere_contact_body const *first_body, s_physlib_sphere_contact_body const *second_body, s_physlib_contact_query_input const *input, c_physlib_sphere_contact_collector *collector)
{
	physlib_timer_try_append("TtSphereSphere");
	s_physlib_sphere_contact_point contact(first_body, second_body);
	if (physlib_sphere_sphere_get_contact(first_body, second_body, input, contact))
	{
		collector->add_contact(&contact);
	}
	physlib_timer_try_append("Et");
}
