// @flags /O2 /GL-
// Havok converts points and directions between local and world space using a 3x4 transform.
// The first three columns rotate both kinds of vector. The fourth translates only points.
#include "havok_query_transform.h"
#include "havok_matrix_compare.h"

// Stores the world point obtained by rotating the local point and adding the origin.
// @retail 0x2da610
void c_transformed_point::transform(const void *matrix, const __m128 *point)
{
	const c_query_transform *m = (const c_query_transform *)matrix;
	__m128 p = *point;
	__m128 z = _mm_add_ps(_mm_mul_ps(m->axes[2], _mm_shuffle_ps(p, p, k_havok_splat_z)), m->position);
	__m128 y = _mm_mul_ps(m->axes[1], _mm_shuffle_ps(p, p, k_havok_splat_y));
	__m128 x = _mm_mul_ps(m->axes[0], _mm_shuffle_ps(p, p, k_havok_splat_x));
	value = _mm_add_ps(_mm_add_ps(x, y), z);
}

// Converts a world point to local coordinates by subtracting the origin and undoing the rotation.
// Both inverse operations transpose the rotation, so the three axes must be orthonormal.
// @retail 0x2da660
void c_query_point::inverse_transform(const c_query_transform *matrix, const __m128 *point)
{
	__m128 d = _mm_sub_ps(*point, matrix->position);
	__m128 c0 = matrix->axes[0];
	__m128 c1 = matrix->axes[1];
	__m128 c2 = matrix->axes[2];
	__m128 t0 = _mm_shuffle_ps(c0, c1, _MM_SHUFFLE(1, 0, 1, 0));
	__m128 t2 = _mm_shuffle_ps(c0, c1, _MM_SHUFFLE(3, 2, 3, 2));
	__m128 t1 = _mm_shuffle_ps(c2, c2, _MM_SHUFFLE(1, 0, 1, 0));
	__m128 t3 = _mm_shuffle_ps(c2, c2, _MM_SHUFFLE(3, 2, 3, 2));
	__m128 row_0 = _mm_shuffle_ps(t0, t1, _MM_SHUFFLE(2, 0, 2, 0));
	__m128 row_1 = _mm_shuffle_ps(t0, t1, _MM_SHUFFLE(3, 1, 3, 1));
	__m128 row_2 = _mm_shuffle_ps(t2, t3, _MM_SHUFFLE(2, 0, 2, 0));
	value = _mm_add_ps(_mm_add_ps(
		_mm_mul_ps(row_0, _mm_shuffle_ps(d, d, k_havok_splat_x)),
		_mm_mul_ps(row_1, _mm_shuffle_ps(d, d, k_havok_splat_y))),
		_mm_mul_ps(row_2, _mm_shuffle_ps(d, d, k_havok_splat_z)));
}

// Rotates a local direction into world space.
// @retail 0x2da6e0
void s_havok_turned_direction::rotate(const c_query_transform *matrix, const __m128 *direction)
{
	__m128 p = *direction;
	value = _mm_add_ps(_mm_add_ps(
		_mm_mul_ps(matrix->axes[0], _mm_shuffle_ps(p, p, k_havok_splat_x)),
		_mm_mul_ps(matrix->axes[1], _mm_shuffle_ps(p, p, k_havok_splat_y))),
		_mm_mul_ps(matrix->axes[2], _mm_shuffle_ps(p, p, k_havok_splat_z)));
}

// Projects a world direction onto the three local axes.
// @retail 0x2da730
void s_havok_turned_direction::inverse_rotate(const c_query_transform *matrix, const __m128 *direction)
{
	__m128 c0 = matrix->axes[0];
	__m128 c1 = matrix->axes[1];
	__m128 c2 = matrix->axes[2];
	__m128 t0 = _mm_shuffle_ps(c0, c1, _MM_SHUFFLE(1, 0, 1, 0));
	__m128 t2 = _mm_shuffle_ps(c0, c1, _MM_SHUFFLE(3, 2, 3, 2));
	__m128 t1 = _mm_shuffle_ps(c2, c2, _MM_SHUFFLE(1, 0, 1, 0));
	__m128 t3 = _mm_shuffle_ps(c2, c2, _MM_SHUFFLE(3, 2, 3, 2));
	__m128 row_0 = _mm_shuffle_ps(t0, t1, _MM_SHUFFLE(2, 0, 2, 0));
	__m128 row_1 = _mm_shuffle_ps(t0, t1, _MM_SHUFFLE(3, 1, 3, 1));
	__m128 row_2 = _mm_shuffle_ps(t2, t3, _MM_SHUFFLE(2, 0, 2, 0));
	__m128 d = *direction;
	value = _mm_add_ps(_mm_add_ps(
		_mm_mul_ps(row_0, _mm_shuffle_ps(d, d, k_havok_splat_x)),
		_mm_mul_ps(row_1, _mm_shuffle_ps(d, d, k_havok_splat_y))),
		_mm_mul_ps(row_2, _mm_shuffle_ps(d, d, k_havok_splat_z)));
}
