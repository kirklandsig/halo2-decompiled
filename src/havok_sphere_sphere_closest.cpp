// @flags /O2 /GL-
// Havok (third-party physics library): creation functions for small objects
// holding a value (their fourth argument) and a 16-bit index that starts at
// -1.
#include "havok_referenced_objects.h"
#include "havok_timer_marks.h"
#include <math.h>
#include <xmmintrin.h>

#include "sphere_pair_agent.h"

// Creates the agent that keeps the contact of two spheres, with no contact id yet.
// @retail 0x2ef970
c_havok_sphere_pair_agent *__cdecl havok_sphere_sphere_agent_create(long arg_0, long arg_1, long arg_2, long value)
{
	return new c_havok_sphere_pair_agent(value);
}

// two spheres closer than the sum of their radii and a tolerance, reported
// with a contact point: on the second sphere's surface along the normal from
// it to the first, with the separation in the point's fourth term

// the identity transform's first axis
extern __declspec(align(16)) const float g_havok_identity_transform[16];
#define g_havok_unit_x g_havok_identity_transform

// a vector of four copies of a float
inline __m128 havok_sphere_pair_splat(float value)
{
	__m128 const single = _mm_set_ss(value);
	return _mm_shuffle_ps(single, single, 0);
}

struct s_havok_sphere_contact_shape
{
	char unknown0[0xc];
	float radius;
};

struct s_havok_sphere_contact_motion
{
	char unknown0[0x50];
	__m128 position;
};

struct s_havok_sphere_contact_body
{
	s_havok_sphere_contact_shape const *shape;
	long key;
	s_havok_sphere_contact_motion const *motion;
};

struct s_havok_sphere_contact_input
{
	long field_0;
	long field_4;
	float tolerance;
};

// where two bodies touch: the point (its fourth term the separation), the
// normal and the two bodies
struct s_havok_sphere_contact_point
{
	__m128 point;
	__m128 normal;
	s_havok_sphere_contact_body const *a;
	s_havok_sphere_contact_body const *b;

	s_havok_sphere_contact_point(s_havok_sphere_contact_body const *a_, s_havok_sphere_contact_body const *b_) : a(a_), b(b_) {}
};

class c_havok_sphere_contact_collector
{
public:
	virtual void slot_0() {}
	virtual void add_contact(s_havok_sphere_contact_point const *contact) {}
};



static __forceinline bool __cdecl havok_sphere_sphere_get_contact(s_havok_sphere_contact_body const *a, s_havok_sphere_contact_body const *b, s_havok_sphere_contact_input const *input, s_havok_sphere_contact_point &contact)
{
	s_havok_sphere_contact_shape const *sphere_a = a->shape;
	s_havok_sphere_contact_shape const *sphere_b = b->shape;
	__m128 const &position_a = a->motion->position;
	__m128 const &position_b = b->motion->position;
	__m128 const offset = _mm_sub_ps(position_a, position_b);
	__m128 const squares = _mm_mul_ps(offset, offset);
	float distance_squared;
	_mm_store_ss(&distance_squared, _mm_add_ss(_mm_shuffle_ps(squares, squares, 0xaa), _mm_add_ss(_mm_shuffle_ps(squares, squares, 0x55), squares)));
	float const reach = input->tolerance + sphere_b->radius + sphere_a->radius;
	if (distance_squared < reach * reach)
	{
		float distance;
		if (distance_squared > 0.0f)
		{
			float inverse = 1.0f / (float)sqrt(distance_squared);
			contact.normal = _mm_mul_ps(havok_sphere_pair_splat(inverse), offset);
			distance = distance_squared * inverse;
		}
		else
		{
			distance = 0.0f;
			contact.normal = *(__m128 const *)g_havok_unit_x;
		}
		float const radius_a = sphere_a->radius;
		float const radius_b = sphere_b->radius;
		distance -= radius_a + radius_b;
		contact.point = _mm_add_ps(position_b, _mm_mul_ps(havok_sphere_pair_splat(sphere_b->radius), contact.normal));
		contact.point.m128_f32[3] = distance;
		return true;
	}
	return false;
}

// @retail 0x2ef9a0
void c_havok_sphere_pair_agent::get_closest_points(s_havok_sphere_contact_body const *a, s_havok_sphere_contact_body const *b, s_havok_sphere_contact_input const *input, c_havok_sphere_contact_collector *collector)
{
	havok_timer_try_append("TtSphereSphere");
	s_havok_sphere_contact_point contact(a, b);
	if (havok_sphere_sphere_get_contact(a, b, input, contact))
	{
		collector->add_contact(&contact);
	}
	havok_timer_try_append("Et");
}

// Passes the contact of two spheres within the tolerance to the collector.
// @retail 0x2efb10
void __cdecl havok_sphere_sphere_closest_points(s_havok_sphere_contact_body const *a, s_havok_sphere_contact_body const *b, s_havok_sphere_contact_input const *input, c_havok_sphere_contact_collector *collector)
{
	havok_timer_try_append("TtSphereSphere");
	s_havok_sphere_contact_point contact(a, b);
	if (havok_sphere_sphere_get_contact(a, b, input, contact))
	{
		collector->add_contact(&contact);
	}
	havok_timer_try_append("Et");
}
