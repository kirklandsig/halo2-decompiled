// @flags /O2 /GL-
// The physics library composes the left rotation with the inverse of the right rotation by
// transposing a copy. The destination must be separate from the left matrix.
#include "physlib_constraint_builders.h"

static inline void physlib_swap_numbers(float &a, float &b)
{
	float t = a;
	a = b;
	b = t;
}

// @retail 0x2da930
void s_physlib_rotation_matrix::physlib_rotation_multiply_by_transpose(s_physlib_rotation const *left,
	s_physlib_rotation const *right)
{
	s_physlib_rotation transpose;
	transpose.m_col0.m_quad = right->m_col0.m_quad;
	transpose.m_col1.m_quad = right->m_col1.m_quad;
	transpose.m_col2.m_quad = right->m_col2.m_quad;

	// Swapping the off-diagonal entries leaves each column's fourth lane untouched.
	physlib_swap_numbers(transpose.m_col1.m_quad.m128_f32[0], transpose.m_col0.m_quad.m128_f32[1]);
	physlib_swap_numbers(transpose.m_col2.m_quad.m128_f32[0], transpose.m_col0.m_quad.m128_f32[2]);
	physlib_swap_numbers(transpose.m_col2.m_quad.m128_f32[1], transpose.m_col1.m_quad.m128_f32[2]);
	physlib_rotation_multiply(left, &transpose);
}
