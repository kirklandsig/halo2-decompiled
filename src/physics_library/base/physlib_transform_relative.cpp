// @flags /O2 /GL-
// Collision queries use a relative transform to express one frame in the coordinates of another.

#include "physlib_query_transform.h"
#include "physlib_shape_extents.h"
#include "physlib_matrix_compare.h"

// Writes the three rows of the rotation from its three axis columns.
// The axes must be orthonormal for this transpose to give the inverse rotation.
inline void physlib_transform_get_axis_rows(const c_query_transform *t, __m128 &row0, __m128 &row1, __m128 &row2)
{
	row0 = t->axes[0];
	row1 = t->axes[1];
	row2 = t->axes[2];
	__m128 row3 = row2;
	_MM_TRANSPOSE4_PS(row0, row1, row2, row3);
}

// Returns the vector in the reference frame, before the change of origin.
inline __m128 physlib_rotate_by_rows(__m128 const &row0, __m128 const &row1, __m128 const &row2, __m128 const &v)
{
	return _mm_add_ps(_mm_add_ps(
		_mm_mul_ps(row0, _mm_shuffle_ps(v, v, k_physlib_splat_x)),
		_mm_mul_ps(row1, _mm_shuffle_ps(v, v, k_physlib_splat_y))),
		_mm_mul_ps(row2, _mm_shuffle_ps(v, v, k_physlib_splat_z)));
}

// Express the source in the reference frame. The loop rotates the three axes and the position together.
// Only the position needs the extra subtraction of the rotated reference origin.
// @retail 0x2da4d0
void c_query_transform::inverse_product(const c_query_transform *reference, const c_query_transform *source)
{
	__m128 row0;
	__m128 row1;
	__m128 row2;
	physlib_transform_get_axis_rows(reference, row0, row1, row2);
	// The fourth column is position, stored immediately after axes.
	for (long i = 0; i < k_physlib_transform_column_count; i++)
	{
		(&axes[0])[i] = physlib_rotate_by_rows(row0, row1, row2, (&source->axes[0])[i]);
	}
	// The transpose is repeated here to match the original's code. The result must be separate
	// from reference because the rotation is read again after the writes above.
	physlib_transform_get_axis_rows(reference, row0, row1, row2);
	position = _mm_sub_ps(position, physlib_rotate_by_rows(row0, row1, row2, reference->position));
}
