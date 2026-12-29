// @flags /O2 /GL-
// The physics library uses a 3x4 transform to move points and directions between coordinate frames.
// The frames can belong to two shapes or to a shape and the world.
// The first three columns rotate both kinds of vector. The fourth translates only points.
// The first shuffles of a transpose pair x and y or z and w from two columns.
// The even lanes of each pair give the x or z row and the odd lanes of the first give y.
#include "physlib_query_transform.h"
#include "physlib_matrix_compare.h"
#include "physlib_convex_pair.h"

// Stores the point in the destination frame by rotating it and adding the origin.
// @retail 0x2da610
void c_transformed_point::transform(const void *matrix, const __m128 *point)
{
	// The generic matrix address points to three axes followed by the origin.
	const c_query_transform *m = (const c_query_transform *)matrix;
	__m128 p = *point;
	__m128 z = _mm_add_ps(_mm_mul_ps(m->axes[2], _mm_shuffle_ps(p, p, k_physlib_splat_z)), m->position);
	__m128 y = _mm_mul_ps(m->axes[1], _mm_shuffle_ps(p, p, k_physlib_splat_y));
	__m128 x = _mm_mul_ps(m->axes[0], _mm_shuffle_ps(p, p, k_physlib_splat_x));
	value = _mm_add_ps(_mm_add_ps(x, y), z);
}

// Converts a point to local coordinates by subtracting the origin and undoing the rotation.
// The transpose gives the inverse rotation only when the three axes are orthonormal.
// @retail 0x2da660
void c_query_point::inverse_transform(const c_query_transform *matrix, const __m128 *point)
{
	__m128 d = _mm_sub_ps(*point, matrix->position);
	__m128 c0 = matrix->axes[0];
	__m128 c1 = matrix->axes[1];
	__m128 c2 = matrix->axes[2];
	__m128 t0 = _mm_shuffle_ps(c0, c1, k_pair_shuffle_xy_pair);
	__m128 t2 = _mm_shuffle_ps(c0, c1, k_pair_shuffle_zw_pair);
	__m128 t1 = _mm_shuffle_ps(c2, c2, k_pair_shuffle_xy_pair);
	__m128 t3 = _mm_shuffle_ps(c2, c2, k_pair_shuffle_zw_pair);
	__m128 row_0 = _mm_shuffle_ps(t0, t1, k_pair_shuffle_even_lanes);
	__m128 row_1 = _mm_shuffle_ps(t0, t1, k_pair_shuffle_odd_lanes);
	__m128 row_2 = _mm_shuffle_ps(t2, t3, k_pair_shuffle_even_lanes);
	value = _mm_add_ps(_mm_add_ps(
		_mm_mul_ps(row_0, _mm_shuffle_ps(d, d, k_physlib_splat_x)),
		_mm_mul_ps(row_1, _mm_shuffle_ps(d, d, k_physlib_splat_y))),
		_mm_mul_ps(row_2, _mm_shuffle_ps(d, d, k_physlib_splat_z)));
}

// Rotates a local direction into the destination frame.
// @retail 0x2da6e0
void s_physlib_turned_direction::rotate(const c_query_transform *matrix, const __m128 *direction)
{
	__m128 p = *direction;
	value = _mm_add_ps(_mm_add_ps(
		_mm_mul_ps(matrix->axes[0], _mm_shuffle_ps(p, p, k_physlib_splat_x)),
		_mm_mul_ps(matrix->axes[1], _mm_shuffle_ps(p, p, k_physlib_splat_y))),
		_mm_mul_ps(matrix->axes[2], _mm_shuffle_ps(p, p, k_physlib_splat_z)));
}

// Stores the dot product of the direction with each of the three matrix columns.
// With orthonormal axes, these products give the direction in local coordinates.
// The penetration search also uses this operation to project three corner offsets onto a face normal.
// @retail 0x2da730
void s_physlib_turned_direction::inverse_rotate(const c_query_transform *matrix, const __m128 *direction)
{
	__m128 c0 = matrix->axes[0];
	__m128 c1 = matrix->axes[1];
	__m128 c2 = matrix->axes[2];
	__m128 t0 = _mm_shuffle_ps(c0, c1, k_pair_shuffle_xy_pair);
	__m128 t2 = _mm_shuffle_ps(c0, c1, k_pair_shuffle_zw_pair);
	__m128 t1 = _mm_shuffle_ps(c2, c2, k_pair_shuffle_xy_pair);
	__m128 t3 = _mm_shuffle_ps(c2, c2, k_pair_shuffle_zw_pair);
	__m128 row_0 = _mm_shuffle_ps(t0, t1, k_pair_shuffle_even_lanes);
	__m128 row_1 = _mm_shuffle_ps(t0, t1, k_pair_shuffle_odd_lanes);
	__m128 row_2 = _mm_shuffle_ps(t2, t3, k_pair_shuffle_even_lanes);
	__m128 d = *direction;
	value = _mm_add_ps(_mm_add_ps(
		_mm_mul_ps(row_0, _mm_shuffle_ps(d, d, k_physlib_splat_x)),
		_mm_mul_ps(row_1, _mm_shuffle_ps(d, d, k_physlib_splat_y))),
		_mm_mul_ps(row_2, _mm_shuffle_ps(d, d, k_physlib_splat_z)));
}
