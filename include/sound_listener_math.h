/* Build a listener frame and express world velocity along its forward, left and up axes.
   Vehicles use the same velocity transform. */

#ifndef SOUND_LISTENER_MATH_H
#define SOUND_LISTENER_MATH_H

#include "vector_products.h"

/* Builds a unit-scale frame at the origin. The left axis is up crossed with forward. forward and up are copied
   as they are. world_vector_to_listener needs them at unit length and at right angles. */
static inline void matrix4x3_from_axes_inline(transform4x3f *out, vector3f const *forward, vector3f const *up)
{
	out->scale = 1.0f;
	out->forward = *forward;
	cross3f_staged(up, forward, &out->left);
	out->up = *up;
	real_point3d_set(&out->position, 0.0f, 0.0f, 0.0f);
}

/* Use the supplied position as the origin of the frame. */
static inline void matrix4x3_from_point_and_axes_inline(
	transform4x3f *out, point3f const *position, vector3f const *forward, vector3f const *up)
{
	matrix4x3_from_axes_inline(out, forward, up);
	out->position = *position;
}

/* Expresses a world vector along the forward, left and up axes of a frame. This undoes the frame's rotation
   and scale and leaves its position out. The scale must not be zero, and the axes must have unit length and be
   at right angles to each other. */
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
