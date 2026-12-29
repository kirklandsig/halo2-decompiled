// @flags /O2 /arch:SSE /Gr
// The bounds of a box that is turned and moved by a transform.
#include "base_definitions.h"
#include <xmmintrin.h>
#include "sphere_box_contact.h"
#include "physlib_box_bounds.h"
#include "physlib_matrix_compare.h"

__declspec(align(16)) const dword g_physlib_vector_absolute_value_mask[4] = {
	k_physlib_float_magnitude_mask, k_physlib_float_magnitude_mask,
	k_physlib_float_magnitude_mask, k_physlib_float_magnitude_mask
};
extern __declspec(align(16)) const unsigned long g_physlib_vector_sign_mask[4];

// Finds the expanded axis-aligned bounds of a transformed box from its local center and half extents.
// The output holds the lower corner followed by the upper corner.
// The box's reach along each world axis is the sum of the absolute values of its three turned half extents, plus
// the expansion. The corners first hold the reach and its negative. The transformed center is added at the end.
// The explicit __cdecl calling convention is for physics library callers.
// @retail 0x1ce210 standard
void __cdecl physlib_box_compute_bounds(const __m128 *matrix, const __m128 *extent, const __m128 *center, real expansion, __m128 *output)
{
	const __m128 *column_2 = &matrix[2];
	__m128 *upper = &output[1];
	__m128 *lower = &output[0];
	// box_vector is the half extents here, then the center, then the transformed center.
	// k_physlib_splat_x, k_physlib_splat_y and k_physlib_splat_z each repeat that component in all four lanes.
	__m128 box_vector = *extent;
	// The casts here and at the sign mask below read four integer words as the bits of a single vector.
	// ANDing with this mask gives the absolute value of each lane.
	__m128 absolute_mask = *(__m128 *)g_physlib_vector_absolute_value_mask;
	__m128 z_term = *column_2;
	__m128 margin = _mm_set1_ps(expansion);
	__m128 product = _mm_shuffle_ps(box_vector, box_vector, k_physlib_splat_z);
	product = _mm_mul_ps(product, z_term);
	__m128 x_term = _mm_shuffle_ps(box_vector, box_vector, k_physlib_splat_x);
	__m128 extent_y = _mm_shuffle_ps(box_vector, box_vector, k_physlib_splat_y);
	z_term = _mm_and_ps(product, absolute_mask);
	z_term = _mm_add_ps(z_term, margin);
	product = _mm_and_ps(_mm_mul_ps(extent_y, matrix[1]), absolute_mask);
	x_term = _mm_and_ps(_mm_mul_ps(x_term, matrix[0]), absolute_mask);
	*upper = _mm_add_ps(_mm_add_ps(x_term, product), z_term);
	*lower = _mm_xor_ps(*upper, *(__m128 *)g_physlib_vector_sign_mask);
	box_vector = *center;
	z_term = _mm_add_ps(_mm_mul_ps(*column_2, _mm_shuffle_ps(box_vector, box_vector, k_physlib_splat_z)), matrix[3]);
	product = _mm_mul_ps(matrix[1], _mm_shuffle_ps(box_vector, box_vector, k_physlib_splat_y));
	x_term = _mm_mul_ps(matrix[0], _mm_shuffle_ps(box_vector, box_vector, k_physlib_splat_x));
	box_vector = _mm_add_ps(_mm_add_ps(x_term, product), z_term);
	*upper = _mm_add_ps(*upper, box_vector);
	*lower = _mm_add_ps(*lower, box_vector);
}
