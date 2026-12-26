// @flags /O2 /GL-
// Havok (third-party physics library): setting a capsule from its description, and finding the end of a
// capsule's segment that lies furthest along a direction.
#include "physics_part_tables.h"

enum
{
	k_capsule_first_end_offset = 0,
	k_capsule_second_end_offset = (long)sizeof(__m128)
};

// Bit pattern of 0.5f stored in the fourth lane with the endpoint byte offset in the low bits.
#define k_support_vertex_tag_bits 0x3f000000

struct c_havok_shape_user_value
{
	char reference_header[8];
	long user_value;

	void havok_shape_set_user_value(long const *value);
};

// The radius field preserves the bits of the floating-point radius when copied to each end point.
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

	void havok_capsule_set_description(s_havok_capsule_input const *description);
};

// Sets the user value and both end points, with the radius as the fourth term of each. The shape's own radius
// is not set here.
// @retail 0x2ddd00
void c_havok_capsule_target_view::havok_capsule_set_description(s_havok_capsule_input const *description)
{
	((c_havok_shape_user_value *)this)->havok_shape_set_user_value(&description->user_value);
	endpoint_a = description->endpoint_a;
	((long *)&endpoint_a)[3] = description->radius;
	endpoint_b = description->endpoint_b;
	((long *)&endpoint_b)[3] = description->radius;
}

// Gives the end of the segment furthest along the direction, the second end when both are equally far.
// The convex search saves the low 16 bits of the fourth component as the vertex ID.
// For a capsule this is the byte offset from endpoint_a that gather uses to recover the endpoint.
// @retail 0x2ddd30
void c_physics_capsule_shape::get_support(__m128 const *direction, __m128 *out) const
{
	__m128 const start = endpoint_a;
	__m128 const end = endpoint_b;
	__m128 product = _mm_mul_ps(_mm_sub_ps(end, start), *direction);
	float dot;
	_mm_store_ss(&dot, _mm_add_ss(_mm_shuffle_ps(product, product, 0xaa),
		_mm_add_ss(_mm_shuffle_ps(product, product, 0x55), product)));
	long end_offset;
	if (dot < 0.0f)
	{
		*out = start;
		end_offset = k_capsule_first_end_offset;
	}
	else
	{
		*out = end;
		end_offset = k_capsule_second_end_offset;
	}
	((long *)out)[3] = end_offset | k_support_vertex_tag_bits;
}
