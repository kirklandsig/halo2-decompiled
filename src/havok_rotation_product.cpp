// @flags /O2 /GL-
// Havok composes two 3x3 rotations by applying the left matrix to each column of the right matrix.
// The destination must be separate from the left matrix.
#include "havok_matrix_compare.h"
#include "havok_constraint_builders.h"

// Multiplies one column of the right matrix by the left matrix and stores the result in out.
// Each splat repeats one coordinate of the right column across all four lanes.
static inline void havok_rotate_by_matrix_columns(hkVector4 &out, const hkVector4 *left_columns, const __m128 &right_column)
{
	out.m_quad = _mm_add_ps(_mm_add_ps(
		_mm_mul_ps(left_columns[0].m_quad, _mm_shuffle_ps(right_column, right_column, k_havok_splat_x)),
		_mm_mul_ps(left_columns[1].m_quad, _mm_shuffle_ps(right_column, right_column, k_havok_splat_y))),
		_mm_mul_ps(left_columns[2].m_quad, _mm_shuffle_ps(right_column, right_column, k_havok_splat_z)));
}

// @retail 0x2da8c0
void s_havok_rotation_matrix::havok_rotation_multiply(hkRotation const *left, hkRotation const *right)
{
	hkVector4 *out = &columns.m_col0;
	const hkVector4 *in = &right->m_col0;
	for (int i = 0; i < k_havok_matrix_columns; i++)
	{
		havok_rotate_by_matrix_columns(out[i], &left->m_col0, in[i].m_quad);
	}
}
