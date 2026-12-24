/* Builds a matrix from a position and two axes, and turns a world vector into the frame of a matrix. The
   sound listeners (sound_playback.cpp) use both, the vehicles (vehicles.cpp) the second. */

#ifndef SOUND_LISTENER_MATH_H
#define SOUND_LISTENER_MATH_H

#include "vector_products.h"

/* The matrix has scale 1, its origin at zero and left = up x forward. matrix4x3_from_forward_and_up does the
   same as a function that is called. */
static inline void matrix4x3_from_axes_inline(transform4x3f *out, vector3f const *forward, vector3f const *up)
{
	out->scale = 1.0f;
	out->forward = *forward;
	cross3f_staged(up, forward, &out->left);
	out->up = *up;
	real_point3d_set(&out->position, 0.0f, 0.0f, 0.0f);
}

/* The same with a position. matrix4x3_from_position_and_axes is the function that is called. */
static inline void matrix4x3_from_point_and_axes_inline(transform4x3f *out, point3f const *position, vector3f const *forward, vector3f const *up)
{
	matrix4x3_from_axes_inline(out, forward, up);
	out->position = *position;
}

/* Undoes the rotation and the scale of the matrix on a vector; the position plays no part. The result has
   the parts along forward, left and up. matrix4x3_unapply_vector is the function that is called. */
static inline void world_vector_to_listener(transform4x3f const *matrix, vector3f const *vector, vector3f *result)
{
	real x = vector->i;
	real y = vector->j;
	real z = vector->k;
	if (matrix->scale != 1.0f)
	{
		real inverse = 1.0f / matrix->scale;
		x = inverse * x;
		y = inverse * y;
		z = inverse * z;
	}
	result->i = matrix->forward.k * z + matrix->forward.j * y + matrix->forward.i * x;
	result->j = matrix->left.k * z + matrix->left.j * y + matrix->left.i * x;
	result->k = matrix->up.k * z + matrix->up.j * y + matrix->up.i * x;
}

#endif
