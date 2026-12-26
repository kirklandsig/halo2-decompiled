// @flags /O2 /GL-
// Havok composes two 3x4 transforms stored as three rotation columns followed by a translation.
#include "havok_shape_extents.h"

static inline void havok_rotate_by_transform_columns(__m128 &out, const __m128 *m, const __m128 &p)
{
	out = _mm_add_ps(_mm_add_ps(
		_mm_mul_ps(m[0], _mm_shuffle_ps(p, p, 0x00)),
		_mm_mul_ps(m[1], _mm_shuffle_ps(p, p, 0x55))),
		_mm_mul_ps(m[2], _mm_shuffle_ps(p, p, 0xaa)));
}

// The result applies the child first, then the parent. Only the last column receives the parent's translation.
// The result must be separate from the parent because each iteration uses all three of its rotation columns.
// @retail 0x2da450
void s_extent_transform::compose(s_extent_transform const *parent, s_extent_transform const *child)
{
	for (int i = 0; i < 4; i++)
	{
		havok_rotate_by_transform_columns(columns[i], parent->columns, child->columns[i]);
	}
	columns[3] = _mm_add_ps(columns[3], parent->columns[3]);
}
