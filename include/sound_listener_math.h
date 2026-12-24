/* Builds a matrix from a position and two axes, and turns a world vector into the frame of a matrix. The
   sound listeners (sound_playback.cpp) use both, the vehicles (vehicles.cpp) the second. */

#ifndef SOUND_LISTENER_MATH_H
#define SOUND_LISTENER_MATH_H

#include "vector_products.h"

/* Like matrix4x3_from_forward_and_up, this sets scale to 1, the origin to zero and left to up x forward. */
static inline void matrix4x3_from_axes_inline(transform4x3f *out, vector3f const *forward, vector3f const *up)
{
	out->scale = 1.0f;
	out->forward = *forward;
	cross3f_staged(up, forward, &out->left);
	out->up = *up;
	real_point3d_set(&out->position, 0.0f, 0.0f, 0.0f);
}

/* This is the inline form of matrix4x3_from_position_and_axes. */
static inline void matrix4x3_from_point_and_axes_inline(transform4x3f *out, point3f const *position, vector3f const *forward, vector3f const *up)
{
	matrix4x3_from_axes_inline(out, forward, up);
	out->position = *position;
}

/* Like matrix4x3_unapply_vector, this undoes rotation and scale without applying translation.
   The result gives the components along forward, left and up. */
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
