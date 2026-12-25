/* Products, sums and scalings of vectors in space, and the small constructions made from them: a rotation
   matrix, a midpoint, a plane. Some appear twice with their terms in another order, because the original's
   code sums them in that order. */

#ifndef VECTOR_PRODUCTS_H
#define VECTOR_PRODUCTS_H

#include "real_math_types.h"

/* The cross product a x b; result must not be one of the inputs. The order of the factors matches the
   original's code. */
static inline void cross3f(vector3f const *a, vector3f const *b, vector3f *result)
{
	result->i = a->j * b->k - b->j * a->k;
	result->j = a->k * b->i - b->k * a->i;
	result->k = a->i * b->j - b->i * a->j;
}

/* Computes all components of a x b before storing any of them, so result may be either input. */
static inline void cross3f_staged(vector3f const *a, vector3f const *b, vector3f *result)
{
	real k = a->i * b->j - a->j * b->i;
	real j = a->k * b->i - a->i * b->k;
	real i = a->j * b->k - a->k * b->j;

	result->i = i;
	result->j = j;
	result->k = k;
}

/* The output may be the vector itself. */
static inline void vector3f_negate_inline(vector3f const *vector, vector3f *result)
{
	result->i = 0.0f - vector->i;
	result->j = 0.0f - vector->j;
	result->k = 0.0f - vector->k;
}

/* Sums the dot product in i, k, j order to match the original's code. */
static __forceinline real basis_dot_xzy(vector3f const *a, vector3f const *b)
{
	real result = a->i * b->i;
	result += b->k * a->k;
	real side = a->j;
	side *= b->j;
	result += side;
	return result;
}

/* Sums the dot product in k, i, j order to match the original's code. */
static __forceinline real dot3f_kij(vector3f const *a, vector3f const *b)
{
	real result = a->k * b->k;
	result += b->i * a->i;
	result += b->j * a->j;
	return result;
}

/* Returns (a x b) . c, positive when the turn from a to b appears counterclockwise from the tip of c. */
static inline real triple_product3f(vector3f const *a, vector3f const *b, vector3f const *c)
{
	vector3f cross;

	cross3f(a, b, &cross);
	return dot3f(&cross, c);
}

/* Multiplies in double precision and rounds each component back to real. The output may be the input. */
static inline vector3f *scale_vector_by_double(vector3f const *input, double scale, vector3f *output)
{
	output->i = scale * input->i;
	output->j = scale * input->j;
	output->k = scale * input->k;
	return output;
}

/* Rotates the vector by the matrix: the sum of the matrix's forward, left and up axes, scaled by i, j and k.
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

/* Either input can hold the sum. */
static __forceinline void vector3f_add(vector3f const *a, vector3f const *b, vector3f *result)
{
	result->i = a->i + b->i;
	result->j = a->j + b->j;
	result->k = a->k + b->k;
}

static inline void point3f_midpoint(point3f const *a, point3f const *b, point3f *result)
{
	result->x = (a->x + b->x) * 0.5f;
	result->y = (a->y + b->y) * 0.5f;
	result->z = (a->z + b->z) * 0.5f;
}

/* Stores a + b * scale in result, which may be either input. */
static __forceinline void vector3f_add_scaled(vector3f const *a, vector3f const *b, real scale, vector3f *result)
{
	result->i = a->i + b->i * scale;
	result->j = a->j + b->j * scale;
	result->k = a->k + b->k * scale;
}

/* Computes (second - first) * scale for points or vectors given as three reals. */
static __forceinline void scaled_difference3f(real const *first, real const *second, real scale, real *result)
{
    for (long component = 0; component < 3; ++component)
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

/* Stores point + vector * t in result, which may be the point itself. */
static inline void point_offset_along_vector(point3f const *point, vector3f const *vector, real t, point3f *result)
{
	result->x = vector->i * t + point->x;
	result->y = vector->j * t + point->y;
	result->z = vector->k * t + point->z;
}

/* Copies the normal unchanged. With a unit normal, d is the signed distance from the origin to the
   plane through the point, measured along the normal. */
static inline void plane3f_from_normal_and_point(plane3f *plane, vector3f const *normal, point3f const *point)
{
	plane->n = *normal;
	plane->d = dot3f(&plane->n, (vector3f const *)point);
}

#endif
