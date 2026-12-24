/* SOUND_LISTENER_MATH.H: a matrix built from two axes, and a vector taken into its frame (the sound listeners,
   src/sound_playback.cpp) */

#ifndef SOUND_LISTENER_MATH_H
#define SOUND_LISTENER_MATH_H

#include "vector_products.h"

/* scale 1, the forward and up axes, left = up x forward, and the origin (function_141710 is this out of line) */
static inline void matrix4x3_from_axes_inline(transform4x3f *out, vector3f const *forward, vector3f const *up)
{
	out->scale = 1.0f;
	out->forward = *forward;
	cross3f_staged(up, forward, &out->left);
	out->up = *up;
	real_point3d_set(&out->position, 0.0f, 0.0f, 0.0f);
}

/* the same at a point (matrix4x3_from_position_and_axes is this out of line) */
static inline void matrix4x3_from_point_and_axes_inline(transform4x3f *out, point3f const *position, vector3f const *forward, vector3f const *up)
{
	matrix4x3_from_axes_inline(out, forward, up);
	out->position = *position;
}

/* the vector in the matrix's frame: scaled by 1 / scale and dotted with the axes (matrix4x3_unapply_vector is this out of line) */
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
