// @flags /O2 /GL-
// Finds the corner of a triangle that lies farthest along a direction, its support vertex.
// Collision queries on pairs of convex shapes ask for this corner. The reach calculation uses it too
// and adds the triangle's radius to that corner's projection.
#include "physlib_shape_vertex_layout.h"
#include "physlib_matrix_compare.h"
#include "triangle_shape.h"

// Writes the corner farthest along direction to out, with its vertex ID in the fourth component.
// The corner with the largest dot product is the support vertex. Ties favor corner 1, then 2, then 0.
// The ID is the corner's byte offset from the first corner (0x00, 0x10 or 0x20). It occupies the low
// 16 bits, which let c_convex_shape::gather retrieve the same corner. The upper bits are 0x3f000000
// (k_physlib_vertex_id_float_tag), the bits of 0.5, which keep the component a normal float.
// @retail 0x2fcfd0
void c_triangle_shape::get_support(__m128 const *direction, __m128 *out) const
{
	__m128 row0 = corners[0];
	__m128 row1 = corners[1];
	__m128 row2 = corners[2];
	__m128 row3 = row2; // The transpose takes four rows. Only three corners compete.
	_MM_TRANSPOSE4_PS(row0, row1, row2, row3);
	__m128 const d = *direction;
	__m128 dots = _mm_add_ps(_mm_add_ps(
		_mm_mul_ps(row0, _mm_shuffle_ps(d, d, k_physlib_splat_x)),
		_mm_mul_ps(row1, _mm_shuffle_ps(d, d, k_physlib_splat_y))),
		_mm_mul_ps(row2, _mm_shuffle_ps(d, d, k_physlib_splat_z)));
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
	*out = *(__m128 const *)((char const *)corners + offset);
	// The ID occupies the bits of the fourth float.
	((long *)out)[3] = offset | k_physlib_vertex_id_float_tag;
}
