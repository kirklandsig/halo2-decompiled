/* MATRIX_TRANSFORM.H: vectors, points and planes carried by a matrix, shared by several files */

#ifndef MATRIX_TRANSFORM_H
#define MATRIX_TRANSFORM_H

#include "real_math_types.h"

/* the vector rotated by the matrix's forward, left and up axes (no translation) */
inline void matrix_transform_vector(transform4x3f const *matrix, vector3f const *vector, vector3f *result)
{
	real i = vector->i;
	real j = vector->j;
	real k = vector->k;

	result->i = matrix->forward.i * i + matrix->left.i * j + matrix->up.i * k;
	result->j = matrix->forward.j * i + matrix->left.j * j + matrix->up.j * k;
	result->k = matrix->forward.k * i + matrix->left.k * j + matrix->up.k * k;
}

/* the point scaled, rotated and moved by the matrix into out (which may be the point itself): the text of 0x142570,
   which retail calls in some functions and expands in others */
static inline point3f *matrix_transform_point(transform4x3f const *matrix, point3f const *point, point3f *out)
{
	real x = point->x;
	real y = point->y;
	real z = point->z;

	if (matrix->scale != 1.0f)
	{
		x = matrix->scale * x;
		y = matrix->scale * y;
		z = matrix->scale * z;
	}
	out->x = matrix->up.i * z + matrix->left.i * y + matrix->forward.i * x + matrix->position.x;
	out->y = matrix->up.j * z + matrix->left.j * y + matrix->forward.j * x + matrix->position.y;
	out->z = matrix->up.k * z + matrix->left.k * y + matrix->forward.k * x + matrix->position.z;
	return out;
}

/* the plane carried by the matrix into result (which may be the plane itself) */
static inline void matrix_transform_plane(transform4x3f const *matrix, plane3f const *source, plane3f *result)
{
	real distance = source->d;
	vector3f *normal = &result->n;

	matrix_transform_vector(matrix, &source->n, normal);
	result->d = distance * matrix->scale + dot3f(normal, (vector3f const *)&matrix->position);
}

/* the vector rotated by the matrix's axes into out (which may be the vector itself) */
__forceinline vector3f *matrix3x3_rotate_vector(matrix3x3 const *matrix, vector3f const *vector, vector3f *out)
{
	vector3f copy;
	if (vector == out)
	{
		copy = *vector;
		vector = &copy;
	}
	out->i = matrix->forward.i * vector->i + matrix->left.i * vector->j + matrix->up.i * vector->k;
	out->j = matrix->forward.j * vector->i + matrix->left.j * vector->j + matrix->up.j * vector->k;
	out->k = matrix->forward.k * vector->i + matrix->left.k * vector->j + matrix->up.k * vector->k;
	return out;
}

#endif
