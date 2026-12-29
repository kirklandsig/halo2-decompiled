// @flags /O2 /GL-
// The physics library composes two 3x4 transforms stored as three rotation columns followed by a translation.
#include "physlib_shape_extents.h"
#include "physlib_matrix_compare.h"

// Rotates one column by weighting the three axes with its x, y and z components.
static inline void physlib_rotate_by_transform_columns(__m128 &out, const __m128 *m, const __m128 &p)
{
	out = _mm_add_ps(_mm_add_ps(
		_mm_mul_ps(m[0], _mm_shuffle_ps(p, p, k_physlib_splat_x)),
		_mm_mul_ps(m[1], _mm_shuffle_ps(p, p, k_physlib_splat_y))),
		_mm_mul_ps(m[2], _mm_shuffle_ps(p, p, k_physlib_splat_z)));
}

// The result applies the child first, then the parent. Only the last column receives the parent's translation.
// The result must be separate from the parent because each iteration uses all three of its rotation columns.
// @retail 0x2da450
void s_extent_transform::compose(s_extent_transform const *parent, s_extent_transform const *child)
{
	for (int i = 0; i < k_physlib_transform_column_count; i++)
	{
		physlib_rotate_by_transform_columns(columns[i], parent->columns, child->columns[i]);
	}
	columns[3] = _mm_add_ps(columns[3], parent->columns[3]);
}
