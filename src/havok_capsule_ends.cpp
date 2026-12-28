// @flags /O2 /GL-
// Havok (third-party physics library): setting a capsule from its description, and finding the end of a
// capsule's segment that lies furthest along a direction.
// The capsule covers all points within its radius of that segment.
#include "havok_shuffle_orders.h"
#include "havok_capsule_description.h"
#include "havok_shape_vertex_layout.h"
#include "physics_part_tables.h"
#include "shape_user_value.h"

enum
{
	k_capsule_first_end_offset = 0,
	k_capsule_second_end_offset = (long)sizeof(__m128)
};

// Sets the user value and both end points, with the radius as the fourth term of each. The shape's own radius
// is not set here.
// @retail 0x2ddd00
void c_havok_capsule_description_view::havok_capsule_set_description(s_havok_capsule_values const *description)
{
	((c_havok_shape_user_value *)this)->havok_shape_set_user_value(&description->user_value);
	endpoint_a = description->endpoint_a;
	// The description supplies the radius as its raw 32 bits.
	((long *)&endpoint_a)[3] = description->radius_or_child;
	endpoint_b = description->endpoint_b;
	((long *)&endpoint_b)[3] = description->radius_or_child;
}

// Gives the end of the segment furthest along the direction, the second end when both are equally far.
// k_shuffle_splat_z and k_shuffle_splat_y bring the z and y products into the first lane to add them to x.
// The low 16 bits of the fourth component of out get the vertex ID, which the convex search saves.
// For a capsule the ID is the byte offset from endpoint_a. c_convex_shape::gather uses it to recover the endpoint.
// @retail 0x2ddd30
void c_physics_capsule_shape::get_support(__m128 const *direction, __m128 *out) const
{
	__m128 const start = endpoint_a;
	__m128 const end = endpoint_b;
	__m128 product = _mm_mul_ps(_mm_sub_ps(end, start), *direction);
	float dot;
	_mm_store_ss(&dot, _mm_add_ss(_mm_shuffle_ps(product, product, k_shuffle_splat_z),
		_mm_add_ss(_mm_shuffle_ps(product, product, k_shuffle_splat_y), product)));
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
	((long *)out)[3] = end_offset | k_havok_vertex_id_float_tag;
}
