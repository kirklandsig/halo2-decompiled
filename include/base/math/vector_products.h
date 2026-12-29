/* Products, sums and scalings of vectors in space, and the small constructions made from them, including a rotation
   matrix, a midpoint and a plane. Some appear twice with their terms in another order, because the original's
   code sums them in that order. */

#ifndef VECTOR_PRODUCTS_H
#define VECTOR_PRODUCTS_H

#include "real_math_types.h"

enum { k_vector3f_component_count = 3 };

/* Writes the cross product of first and second to result, which has to be separate from both inputs.
   The order of the factors matches the original's code. */
static inline void cross3f(vector3f const *first, vector3f const *second, vector3f *result)
{
	result->i = first->j * second->k - second->j * first->k;
	result->j = first->k * second->i - second->k * first->i;
	result->k = first->i * second->j - second->i * first->j;
}

/* Writes the cross product of first and second to result. All components are computed before any is stored,
   so result may be either input. */
static inline void cross3f_staged(vector3f const *first, vector3f const *second, vector3f *result)
{
	real k = first->i * second->j - first->j * second->i;
	real j = first->k * second->i - first->i * second->k;
	real i = first->j * second->k - first->k * second->j;

	result->i = i;
	result->j = j;
	result->k = k;
}

/* Writes the opposite vector to result, which may be the vector itself. */
static inline void vector3f_negate_inline(vector3f const *vector, vector3f *result)
{
	result->i = 0.0f - vector->i;
	result->j = 0.0f - vector->j;
	result->k = 0.0f - vector->k;
}

/* Returns the dot product, summed in i, k, j order to match the original's code. */
static __forceinline real basis_dot_xzy(vector3f const *first, vector3f const *second)
{
	real result = first->i * second->i;
	result += second->k * first->k;
	real side = first->j;
	side *= second->j;
	result += side;
	return result;
}

/* Returns the dot product, summed in k, i, j order to match the original's code. */
static __forceinline real dot3f_kij(vector3f const *first, vector3f const *second)
{
	real result = first->k * second->k;
	result += second->i * first->i;
	result += second->j * first->j;
	return result;
}

/* Returns the cross product of first and second dotted with third. A positive result means a
   counterclockwise turn from first to second as seen from the tip of third. */
static inline real triple_product3f(
	vector3f const *first, vector3f const *second, vector3f const *third)
{
	vector3f cross;

	cross3f(first, second, &cross);
	return dot3f(&cross, third);
}

/* Scales a vector by a double, multiplying in double precision and rounding each component back to real.
   Returns output, which may be the input. */
static inline vector3f *scale_vector_by_double(vector3f const *input, double scale, vector3f *output)
{
	output->i = scale * input->i;
	output->j = scale * input->j;
	output->k = scale * input->k;
	return output;
}

/* Rotates the vector by the matrix. It sums the matrix's forward, left and up axes, scaled by i, j and k.
   result may be the vector itself. */
static inline void vector3f_rotate_into_axes(matrix3x3 const *matrix, vector3f const *vector, vector3f *result)
{
	vector3f copy;

	if (vector == result)
	{
		copy = *vector;
		vector = &copy;
	}
	real i = vector->j * matrix->left.i;
	i += vector->k * matrix->up.i;
	i += vector->i * matrix->forward.i;
	result->i = i;
	real j = vector->i * matrix->forward.j;
	j += vector->j * matrix->left.j;
	j += vector->k * matrix->up.j;
	result->j = j;
	real k = vector->i * matrix->forward.k;
	k += vector->j * matrix->left.k;
	k += vector->k * matrix->up.k;
	result->k = k;
}

/* Writes the sum of two vectors to result, which may be either input. */
static __forceinline void vector3f_add(vector3f const *first, vector3f const *second, vector3f *result)
{
	result->i = first->i + second->i;
	result->j = first->j + second->j;
	result->k = first->k + second->k;
}

/* Writes the point halfway between two points to result, which may be either of them. */
static inline void point3f_midpoint(point3f const *first, point3f const *second, point3f *result)
{
	result->x = (first->x + second->x) * 0.5f;
	result->y = (first->y + second->y) * 0.5f;
	result->z = (first->z + second->z) * 0.5f;
}

/* Stores base + offset * scale in result, which may be either input. */
static __forceinline void vector3f_add_scaled(
	vector3f const *base, vector3f const *offset, real scale, vector3f *result)
{
	result->i = base->i + offset->i * scale;
	result->j = base->j + offset->j * scale;
	result->k = base->k + offset->k * scale;
}

/* Computes (second - first) * scale for points or vectors given as three reals. */
static __forceinline void scaled_difference3f(real const *first, real const *second, real scale, real *result)
{
	for (long component = 0; component < k_vector3f_component_count; ++component)
		result[component] = (second[component] - first[component]) * scale;
}

/* Builds the matrix that rotates about a unit axis by the angle whose sine and cosine are given. Each pair of
   off-diagonal entries shares a product stored in the matrix first to match the original's code. */
static inline void rotation_from_axis_sine_cosine(matrix3x3 *matrix, vector3f const *axis, real sine, real cosine)
{
	vector3f squares;
	squares.i = axis->i * axis->i;
	squares.j = axis->j * axis->j;
	squares.k = axis->k * axis->k;
	vector3f sine_axis;
	sine_axis.i = axis->i * sine;
	sine_axis.j = axis->j * sine;
	sine_axis.k = axis->k * sine;
	matrix->forward.i = (1.0f - squares.i) * cosine + squares.i;
	real t = 1.0f - cosine;
	matrix->forward.j = t * axis->i * axis->j;
	matrix->left.i = matrix->forward.j - sine_axis.k;
	matrix->forward.j += sine_axis.k;
	matrix->left.j = (1.0f - squares.j) * cosine + squares.j;
	matrix->forward.k = ((1.0f - cosine) * axis->k * axis->i);
	matrix->up.i = matrix->forward.k + sine_axis.j;
	matrix->forward.k -= sine_axis.j;
	matrix->up.k = (1.0f - squares.k) * cosine + squares.k;
	matrix->left.k = ((1.0f - cosine) * axis->k * axis->j);
	matrix->up.j = matrix->left.k - sine_axis.i;
	matrix->left.k += sine_axis.i;
}

/* Stores point + vector * scale in result, which may be the point itself. */
static inline void point_offset_along_vector(
	point3f const *point, vector3f const *vector, real scale, point3f *result)
{
	result->x = vector->i * scale + point->x;
	result->y = vector->j * scale + point->y;
	result->z = vector->k * scale + point->z;
}

/* Builds the plane through a point with the given normal, which is copied unchanged. With a unit normal, d is
   the signed distance from the origin to the plane, measured along the normal. */
static inline void plane3f_from_normal_and_point(plane3f *plane, vector3f const *normal, point3f const *point)
{
	plane->n = *normal;
	plane->d = dot3f(&plane->n, (vector3f const *)point);
}

#endif
