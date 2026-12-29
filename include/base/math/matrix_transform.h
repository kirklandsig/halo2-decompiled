/* These transforms carry directions, points and planes between coordinate systems.
   Each result can replace its input. */

#ifndef MATRIX_TRANSFORM_H
#define MATRIX_TRANSFORM_H

#include "real_math_types.h"

/* Rotates a local direction into the other coordinate system. It ignores the scale and position of the transform,
   so a unit direction keeps its length. */
inline void matrix_transform_vector(transform4x3f const *matrix, vector3f const *vector, vector3f *result)
{
	real i = vector->i;
	real j = vector->j;
	real k = vector->k;

	result->i = matrix->forward.i * i + matrix->left.i * j + matrix->up.i * k;
	result->j = matrix->forward.j * i + matrix->left.j * j + matrix->up.j * k;
	result->k = matrix->forward.k * i + matrix->left.k * j + matrix->up.k * k;
}

/* Transforms a local point into the other coordinate system. Scale and rotation precede translation.
   This is the inline form of transform4x3f_apply_point. */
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

/* Transforms a local plane into the other coordinate system. The normal rotates with the frame.
   The plane distance changes with scale and with the component of the translation along the
   rotated normal. */
static inline void matrix_transform_plane(transform4x3f const *matrix, plane3f const *source, plane3f *result)
{
	real distance = source->d;
	vector3f *normal = &result->n;

	matrix_transform_vector(matrix, &source->n, normal);
	result->d = distance * matrix->scale + dot3f(normal, (vector3f const *)&matrix->position);
}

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
