// @flags /O2 /GL-
// Havok composes the left rotation with the inverse of the right rotation by transposing a copy.
// The destination must be separate from the left matrix.
#include "havok_constraint_builders.h"

static inline void havok_swap_numbers(float &a, float &b)
{
	float t = a;
	a = b;
	b = t;
}

// @retail 0x2da930
void s_havok_rotation_matrix::havok_rotation_multiply_by_transpose(hkRotation const *left, hkRotation const *right)
{
	hkRotation transpose;
	transpose.m_col0.m_quad = right->m_col0.m_quad;
	transpose.m_col1.m_quad = right->m_col1.m_quad;
	transpose.m_col2.m_quad = right->m_col2.m_quad;

	// Swapping the off-diagonal entries leaves each column's fourth lane untouched.
	havok_swap_numbers(transpose.m_col1.m_quad.m128_f32[0], transpose.m_col0.m_quad.m128_f32[1]);
	havok_swap_numbers(transpose.m_col2.m_quad.m128_f32[0], transpose.m_col0.m_quad.m128_f32[2]);
	havok_swap_numbers(transpose.m_col2.m_quad.m128_f32[1], transpose.m_col1.m_quad.m128_f32[2]);
	havok_rotation_multiply(left, &transpose);
}
