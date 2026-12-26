// @flags /O2 /GL-
// Collision queries use a relative transform to express one frame in the coordinates of another.

#include <xmmintrin.h>

struct c_query_transform
{
	__m128 axes[3];
	__m128 position;

	void inverse_product(const c_query_transform *a, const c_query_transform *b);
};

// Transposing the axes gives the inverse rotation.
inline void havok_transform_get_axis_rows(const c_query_transform *t, __m128 &row0, __m128 &row1, __m128 &row2)
{
	row0 = t->axes[0];
	row1 = t->axes[1];
	row2 = t->axes[2];
	__m128 row3 = row2;
	_MM_TRANSPOSE4_PS(row0, row1, row2, row3);
}

inline __m128 havok_rotate_by_rows(__m128 const &row0, __m128 const &row1, __m128 const &row2, __m128 const &v)
{
	return _mm_add_ps(_mm_add_ps(
		_mm_mul_ps(row0, _mm_shuffle_ps(v, v, 0x00)),
		_mm_mul_ps(row1, _mm_shuffle_ps(v, v, 0x55))),
		_mm_mul_ps(row2, _mm_shuffle_ps(v, v, 0xaa)));
}

// Express b in the frame of a. The loop rotates the three axes and the position together.
// Only the position needs the extra subtraction of the rotated origin of a.
// @retail 0x2da4d0
void c_query_transform::inverse_product(const c_query_transform *reference, const c_query_transform *source)
{
	__m128 row0;
	__m128 row1;
	__m128 row2;
	havok_transform_get_axis_rows(reference, row0, row1, row2);
	for (long i = 0; i < 4; i++)
	{
		(&axes[0])[i] = havok_rotate_by_rows(row0, row1, row2, (&source->axes[0])[i]);
	}
	// The transpose is repeated here to match the original's code. Reading a again here requires the result to be
	// separate from a.
	havok_transform_get_axis_rows(reference, row0, row1, row2);
	position = _mm_sub_ps(position, havok_rotate_by_rows(row0, row1, row2, reference->position));
}
