// @flags /O2 /GL-
// Two 3x3 matrices compare equal when no corresponding entries differ by more than the tolerance.
#include "physlib_matrix_compare.h"

// The mask clears the sign bit of each difference to get its absolute value.
extern __declspec(align(16)) const unsigned long g_physlib_vector_absolute_value_mask[4];

#define k_xyz_lane_mask 7

// Return true if no corresponding x, y or z values differ by more than the tolerance.
// Ignore the fourth lane of each column. A difference equal to the tolerance passes.
// @retail 0x2da7f0
s_physlib_bool_result s_physlib_comparable_matrix::equal_within(s_physlib_comparable_matrix const &other, float tolerance) const
{
	__m128 const mask = *(__m128 const *)g_physlib_vector_absolute_value_mask;
	__m128 const limit = _mm_set1_ps(tolerance);
	return s_physlib_bool_result(
		(_mm_movemask_ps(_mm_cmplt_ps(limit, _mm_and_ps(_mm_sub_ps(column[0], other.column[0]), mask))) & k_xyz_lane_mask) == 0 &&
		(_mm_movemask_ps(_mm_cmplt_ps(limit, _mm_and_ps(_mm_sub_ps(column[1], other.column[1]), mask))) & k_xyz_lane_mask) == 0 &&
		(_mm_movemask_ps(_mm_cmplt_ps(limit, _mm_and_ps(_mm_sub_ps(column[2], other.column[2]), mask))) & k_xyz_lane_mask) == 0);
}
