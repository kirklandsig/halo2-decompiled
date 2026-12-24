// @flags /O2 /GL-
// Havok tests whether any entry of a 3x3 matrix differs from its counterpart by more than the tolerance.
#include "havok_matrix_compare.h"

// The mask clears the sign bit of each difference to get its absolute value.
extern __declspec(align(16)) const unsigned long g_havok_vector_absolute_value_mask[4];
#define havok_vector_absolute_mask g_havok_vector_absolute_value_mask

// Only the first three lanes of each column count. A difference equal to the tolerance passes.
// @retail 0x2da7f0
s_havok_matrix_comparison_result s_havok_comparable_matrix::equal_within(s_havok_comparable_matrix const &other, float tolerance) const
{
    __m128 const mask = *(__m128 const *)havok_vector_absolute_mask;
    __m128 const limit = _mm_set1_ps(tolerance);
    return s_havok_matrix_comparison_result(
        (_mm_movemask_ps(_mm_cmplt_ps(limit, _mm_and_ps(_mm_sub_ps(column[0], other.column[0]), mask))) & 7) == 0 &&
        (_mm_movemask_ps(_mm_cmplt_ps(limit, _mm_and_ps(_mm_sub_ps(column[1], other.column[1]), mask))) & 7) == 0 &&
        (_mm_movemask_ps(_mm_cmplt_ps(limit, _mm_and_ps(_mm_sub_ps(column[2], other.column[2]), mask))) & 7) == 0);
}
