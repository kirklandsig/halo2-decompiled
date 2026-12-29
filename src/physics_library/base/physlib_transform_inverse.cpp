// @flags /O2 /GL-
// The physics library writes the inverse of a rigid transform to a separate destination.
// Composition can replace the left operand.
#include "physlib_matrix_transpose.h"
#include "physlib_components.h"
#include "physlib_shape_extents.h"
#include "physlib_matrix_compare.h"

extern __declspec(align(16)) const unsigned long g_physlib_vector_sign_mask[4];

// Writes the inverse of source. The transposed rotation takes the negated translation back into local space.
// The input must be separate from the result because the transpose still reads the original columns.
// @retail 0x2da3f0
void s_physlib_pose::transform_set_to_inverse(s_physlib_pose const &source)
{
	// The transpose works on the three rotation columns as arrays of four floats.
	((c_physlib_transposed_matrix *)&m_rotation)->set_transpose(*(c_physlib_transposed_matrix const *)&source.m_rotation);
	__m128 p = _mm_xor_ps(source.m_translation.m_quad, *(const __m128 *)g_physlib_vector_sign_mask);
	m_translation.m_quad = _mm_add_ps(_mm_add_ps(
		_mm_mul_ps(m_rotation.m_col0.m_quad, _mm_shuffle_ps(p, p, k_physlib_splat_x)),
		_mm_mul_ps(m_rotation.m_col1.m_quad, _mm_shuffle_ps(p, p, k_physlib_splat_y))),
		_mm_mul_ps(m_rotation.m_col2.m_quad, _mm_shuffle_ps(p, p, k_physlib_splat_z)));
}

// Replaces this transform with the result of applying right first, then this transform.
// The copy preserves the left operand while composition overwrites its columns.
// @retail 0x2da5d0
void s_physlib_pose::transform_compose_in_place(s_physlib_pose const &right)
{
	s_physlib_pose left;
	left.set(*this);
	// Both views store three rotation columns followed by the translation.
	((s_extent_transform *)this)->compose((s_extent_transform const *)&left, (s_extent_transform const *)&right);
}
