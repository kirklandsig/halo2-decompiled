// @flags /O2 /GL-
// Havok (third-party physics library): setting an object from a
// description: its first value and two vectors, each vector's last word
// taken from the description's second value.
#include "physics_part_tables.h"

struct c_havok_shape_user_value
{
	char unknown0[8];
	long field_8;

	void havok_shape_set_user_value(long const *value);
};

struct s_havok_capsule_input
{
	long user_value;
	long radius;
	char field_8[8];
	__m128 endpoint_a;
	__m128 endpoint_b;
};

class c_havok_capsule_target_view
{
public:
	char field_0[0x10];
	__m128 endpoint_a;
	__m128 endpoint_b;

	void havok_capsule_set_description(s_havok_capsule_input const *arg_0);
};

// Sets the user value and both end points of a capsule, with the radius kept beside each point.
// @retail 0x2ddd00
void c_havok_capsule_target_view::havok_capsule_set_description(s_havok_capsule_input const *arg_0)
{
	((c_havok_shape_user_value *)this)->havok_shape_set_user_value(&arg_0->user_value);
	endpoint_a = arg_0->endpoint_a;
	((long *)&endpoint_a)[3] = arg_0->radius;
	endpoint_b = arg_0->endpoint_b;
	((long *)&endpoint_b)[3] = arg_0->radius;
}

// the end of the segment furthest along a direction, its last word naming
// which end it is
// @retail 0x2ddd30
void c_part_c::get_support(__m128 const *direction, __m128 *out) const
{
	__m128 const start = endpoint_a;
	__m128 const end = endpoint_b;
	__m128 product = _mm_mul_ps(_mm_sub_ps(end, start), *direction);
	float dot;
	_mm_store_ss(&dot, _mm_add_ss(_mm_shuffle_ps(product, product, 0xaa),
		_mm_add_ss(_mm_shuffle_ps(product, product, 0x55), product)));
	long id;
	if (dot < 0.0f)
	{
		*out = start;
		id = 0;
	}
	else
	{
		*out = end;
		id = 0x10;
	}
	((long *)out)[3] = id | 0x3f000000;
}
