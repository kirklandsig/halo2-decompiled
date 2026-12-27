// @flags /O2 /GL-
// Convex collision tests use the furthest corner along a direction to find a triangle's reach.
// The reach calculation adds the triangle's radius to that corner's projection.
#include "havok_shape_vertex_layout.h"
#include "havok_matrix_compare.h"
#include "triangle_shape.h"

// Writes the farthest corner and its vertex ID to out.
// The corner with the largest dot product is the support vertex. Ties favour corner 1, then 2, then 0.
// The fourth word combines 0x3f000000 with the corner's byte offset (0x00, 0x10 or 0x20).
// The low 16 bits let c_convex_shape::gather retrieve the same corner.
// @retail 0x2fcfd0
void c_triangle_shape::get_support(__m128 const *direction, __m128 *out) const
{
	__m128 row0 = vertices[0];
	__m128 row1 = vertices[1];
	__m128 row2 = vertices[2];
	__m128 row3 = row2; // The transpose takes four rows. Only three corners compete.
	_MM_TRANSPOSE4_PS(row0, row1, row2, row3);
	__m128 const d = *direction;
	__m128 dots = _mm_add_ps(_mm_add_ps(
		_mm_mul_ps(row0, _mm_shuffle_ps(d, d, k_havok_splat_x)),
		_mm_mul_ps(row1, _mm_shuffle_ps(d, d, k_havok_splat_y))),
		_mm_mul_ps(row2, _mm_shuffle_ps(d, d, k_havok_splat_z)));
	long offset;
	float best;
	if (dots.m128_f32[2] > dots.m128_f32[1])
	{
		best = dots.m128_f32[2];
		offset = 2 * sizeof(__m128);
	}
	else
	{
		best = dots.m128_f32[1];
		offset = sizeof(__m128);
	}
	if (dots.m128_f32[0] > best)
	{
		offset = 0;
	}
	*out = *(__m128 const *)((char const *)vertices + offset);
	// The ID occupies the bits of the fourth float.
	((long *)out)[3] = offset | k_havok_vertex_id_float_tag;
}
