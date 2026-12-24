// @flags /O2 /GL-
// Havok (third-party physics library): a box's half extents, its corner
// furthest along a direction (w tags which corner), the corners for a list
// of tags, and all eight corners (w holding the radius).
#include "box_shape.h"

extern __declspec(align(16)) const unsigned long g_havok_vector_sign_mask[4];

// the eight corners' signs, by tag (bit 0 x, bit 1 y, bit 2 z), w zero
static __declspec(align(16)) const float g_havok_box_tag_sign_table[8][4] = {
	{1.0f, 1.0f, 1.0f, 0.0f}, {-1.0f, 1.0f, 1.0f, 0.0f}, {1.0f, -1.0f, 1.0f, 0.0f}, {-1.0f, -1.0f, 1.0f, 0.0f},
	{1.0f, 1.0f, -1.0f, 0.0f}, {-1.0f, 1.0f, -1.0f, 0.0f}, {1.0f, -1.0f, -1.0f, 0.0f}, {-1.0f, -1.0f, -1.0f, 0.0f},
};

// the same signs with w one
static __declspec(align(16)) const float g_havok_box_vertex_sign_table[8][4] = {
	{1.0f, 1.0f, 1.0f, 1.0f}, {-1.0f, 1.0f, 1.0f, 1.0f}, {1.0f, -1.0f, 1.0f, 1.0f}, {-1.0f, -1.0f, 1.0f, 1.0f},
	{1.0f, 1.0f, -1.0f, 1.0f}, {-1.0f, 1.0f, -1.0f, 1.0f}, {1.0f, -1.0f, -1.0f, 1.0f}, {-1.0f, -1.0f, -1.0f, 1.0f},
};

void __cdecl havok_box_compute_transformed_bounds(void const *query, const __m128 *half_extents, float tolerance, void *out);

// @retail 0x2fe410
void c_shape_first_vector::get_first_vertex(__m128 *out) const
{
	*out = half_extents;
}

// the query against the box, its tolerance grown by the box's radius
// @retail 0x2fe420
void c_box_shape::get_bounds(void const *query, float tolerance, s_havok_convex_shape_bounds *out) const
{
	havok_box_compute_transformed_bounds(query, &half_extents, tolerance + *(const float *)&collision_radius, out);
}

// @retail 0x2fe450
void c_box_shape::get_support(const __m128 *direction, __m128 *out) const
{
	__m128 corner = half_extents;
	*out = corner;
	corner = _mm_xor_ps(corner, _mm_and_ps(*direction, *(const __m128 *)g_havok_vector_sign_mask));
	*out = corner;
	((unsigned long *)out)[3] = (_mm_movemask_ps(corner) & 7) | 0x3f000000;
}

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
