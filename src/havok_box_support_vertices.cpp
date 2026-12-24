// @flags /O2 /GL-
// Havok (third-party physics library): gives the bounds and the corners of a box shape. A corner is named by
// a tag of three bits.
#include "box_shape.h"

extern __declspec(align(16)) const unsigned long g_havok_vector_sign_mask[4];

// Bits 0, 1 and 2 select the negative ends of the x, y and z axes respectively when set.
static __declspec(align(16)) const float g_havok_box_tag_sign_table[8][4] = {
	{1.0f, 1.0f, 1.0f, 0.0f}, {-1.0f, 1.0f, 1.0f, 0.0f}, {1.0f, -1.0f, 1.0f, 0.0f}, {-1.0f, -1.0f, 1.0f, 0.0f},
	{1.0f, 1.0f, -1.0f, 0.0f}, {-1.0f, 1.0f, -1.0f, 0.0f}, {1.0f, -1.0f, -1.0f, 0.0f}, {-1.0f, -1.0f, -1.0f, 0.0f},
};

// A fourth component of 1 preserves the box radius when get_vertices builds all eight corners.
static __declspec(align(16)) const float g_havok_box_vertex_sign_table[8][4] = {
	{1.0f, 1.0f, 1.0f, 1.0f}, {-1.0f, 1.0f, 1.0f, 1.0f}, {1.0f, -1.0f, 1.0f, 1.0f}, {-1.0f, -1.0f, 1.0f, 1.0f},
	{1.0f, 1.0f, -1.0f, 1.0f}, {-1.0f, 1.0f, -1.0f, 1.0f}, {1.0f, -1.0f, -1.0f, 1.0f}, {-1.0f, -1.0f, -1.0f, 1.0f},
};

void __cdecl havok_box_compute_transformed_bounds(void const *query, const __m128 *half_extents, float tolerance, void *out);

// The first vertex is the corner on the positive side of every axis, which is the half extents themselves.
// @retail 0x2fe410
void c_shape_first_vector::get_first_vertex(__m128 *out) const
{
	*out = half_extents;
}

// Finds the bounds of the box under a transform, which is query. The box's radius is added to the tolerance.
// @retail 0x2fe420
void c_box_shape::get_bounds(void const *query, float tolerance, s_havok_convex_shape_bounds *out) const
{
	havok_box_compute_transformed_bounds(query, &half_extents, tolerance + *(const float *)&collision_radius, out);
}

// Gives the corner farthest along the direction. The fourth component starts with the bits of
// 0.5 (0x3f000000) and carries the corner tag in the lowest three bits.
// The initial store to out matches the original's code.
// @retail 0x2fe450
void c_box_shape::get_support(const __m128 *direction, __m128 *out) const
{
	__m128 corner = half_extents;
	*out = corner;
	corner = _mm_xor_ps(corner, _mm_and_ps(*direction, *(const __m128 *)g_havok_vector_sign_mask));
	*out = corner;
	((unsigned long *)out)[3] = (_mm_movemask_ps(corner) & 7) | 0x3f000000;
}

// Gives the corners that the tags name, with each tag in the fourth component as get_support does it.
// @retail 0x2fe490
void c_box_shape::gather(const unsigned short *tags, int count, __m128 *out) const
{
	for (int i = count - 1; i >= 0; i--)
	{
		*out = _mm_mul_ps(half_extents, *(const __m128 *)g_havok_box_tag_sign_table[*tags]);
		((unsigned long *)out)[3] = *tags | 0x3f000000;
		out++;
		tags++;
	}
}

// Gives all eight corners in the order of their tags, with the box's radius in the fourth component. They are
// made two at a time to match the original's code.
// @retail 0x2fe4f0
__m128 *c_box_shape::get_vertices(__m128 *out) const
{
	__m128 extents = half_extents;
	extents.m128_f32[3] = *(const float *)&collision_radius;
	__m128 *odd = out + 1;
	int i = 0;
	for (int count = 4; count != 0; count--)
	{
		__m128 second = _mm_mul_ps(extents, *(const __m128 *)g_havok_box_vertex_sign_table[i + 1]);
		out[i] = _mm_mul_ps(extents, *(const __m128 *)g_havok_box_vertex_sign_table[i]);
		*odd = second;
		i += 2;
		odd += 2;
	}
	return out;
}
