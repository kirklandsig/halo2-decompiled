// @flags /O2 /GL-
// Gives the bounds and the corners of a box shape. A corner is named by a tag of three bits.
#include "physlib_shape_vertex_layout.h"
#include "box_shape.h"
#include "physlib_box_transformed_bounds.h"

#define k_physlib_box_vertex_tag_mask 7

enum
{
	k_physlib_box_vertex_count = 8,
	k_physlib_box_vertex_pair_count = k_physlib_box_vertex_count / 2,
	k_physlib_vector_lane_count = 4
};

extern __declspec(align(16)) const unsigned long g_physlib_vector_sign_mask[k_physlib_vector_lane_count];

// Bits 0, 1 and 2 select the negative ends of the x, y and z axes respectively when set.
static __declspec(align(16)) const float g_physlib_box_tag_sign_table[k_physlib_box_vertex_count][k_physlib_vector_lane_count] = {
	{1.0f, 1.0f, 1.0f, 0.0f}, {-1.0f, 1.0f, 1.0f, 0.0f}, {1.0f, -1.0f, 1.0f, 0.0f}, {-1.0f, -1.0f, 1.0f, 0.0f},
	{1.0f, 1.0f, -1.0f, 0.0f}, {-1.0f, 1.0f, -1.0f, 0.0f}, {1.0f, -1.0f, -1.0f, 0.0f}, {-1.0f, -1.0f, -1.0f, 0.0f},
};

// A fourth component of 1 preserves the box radius when get_vertices builds all eight corners.
static __declspec(align(16)) const float g_physlib_box_vertex_sign_table[k_physlib_box_vertex_count][k_physlib_vector_lane_count] = {
	{1.0f, 1.0f, 1.0f, 1.0f}, {-1.0f, 1.0f, 1.0f, 1.0f}, {1.0f, -1.0f, 1.0f, 1.0f}, {-1.0f, -1.0f, 1.0f, 1.0f},
	{1.0f, 1.0f, -1.0f, 1.0f}, {-1.0f, 1.0f, -1.0f, 1.0f}, {1.0f, -1.0f, -1.0f, 1.0f}, {-1.0f, -1.0f, -1.0f, 1.0f},
};

// Copies the shape's first vector to out, preserving its fourth component. For a box this is the
// all-positive corner. get_support and gather put a tag in the fourth component, and get_vertices
// puts the rounding radius there.
// @retail 0x2fe410
void c_shape_first_vector::get_first_vertex(__m128 *out) const
{
	*out = half_extents;
}

// Finds the bounds of the box under the transform. The box's radius is added to the tolerance.
// @retail 0x2fe420
void c_box_shape::get_bounds(void const *transform, float tolerance, s_physlib_convex_shape_bounds *out) const
{
	physlib_box_compute_transformed_bounds(transform, &half_extents, tolerance + radius, out);
}

// Gives the corner farthest along the direction. The fourth component holds the bits of 0.5
// with the three-bit corner tag in the lowest bits. direction and out must be separate.
// The initial store to out matches the original's code.
// @retail 0x2fe450
void c_box_shape::get_support(const __m128 *direction, __m128 *out) const
{
	__m128 corner = half_extents;
	*out = corner;
	corner = _mm_xor_ps(corner, _mm_and_ps(*direction, *(const __m128 *)g_physlib_vector_sign_mask));
	*out = corner;
	((unsigned long *)out)[3] = (_mm_movemask_ps(corner) & k_physlib_box_vertex_tag_mask) |
		k_physlib_vertex_id_float_tag;
}

// Gives the corners that the tags name, with each tag in the fourth component as get_support does it.
// @retail 0x2fe490
void c_box_shape::gather(const unsigned short *tags, int count, __m128 *out) const
{
	for (int i = count - 1; i >= 0; i--)
	{
		*out = _mm_mul_ps(half_extents, *(const __m128 *)g_physlib_box_tag_sign_table[*tags]);
		((unsigned long *)out)[3] = *tags | k_physlib_vertex_id_float_tag;
		out++;
		tags++;
	}
}

// Gives all eight corners in tag order with the radius in the fourth component. They are made two at a time to match
// the original's code. Each pair differs only in the sign of x.
// @retail 0x2fe4f0
__m128 *c_box_shape::get_vertices(__m128 *out) const
{
	__m128 extents = half_extents;
	extents.m128_f32[3] = radius;
	__m128 *odd = out + 1;
	int i = 0;
	for (int pairs_remaining = k_physlib_box_vertex_pair_count; pairs_remaining != 0; pairs_remaining--)
	{
		__m128 odd_corner = _mm_mul_ps(extents, *(const __m128 *)g_physlib_box_vertex_sign_table[i + 1]);
		out[i] = _mm_mul_ps(extents, *(const __m128 *)g_physlib_box_vertex_sign_table[i]);
		*odd = odd_corner;
		i += 2;
		odd += 2;
	}
	return out;
}
