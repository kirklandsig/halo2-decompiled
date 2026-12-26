/* The matrix that rotates about a unit axis, for the drawing of particle models and of light samples. */

#ifndef AXIS_ROTATION_MATRIX_H
#define AXIS_ROTATION_MATRIX_H

#include "real_math_types.h"
#include "normalize3d.h"

/* Builds the rotation by an angle, given as its sine and cosine, about a unit axis. The same matrix as
   rotation_from_axis_sine_cosine (vector_products.h) with the products in another order, to match the
   original's code. */
static inline void axis_rotation_from_sine_cosine(vector3f const *axis, real sine, real cosine, matrix3x3 *out)
{
	vector3f axis_squared;
	vector3f axis_sine;
	axis_squared.i = axis->i * axis->i;
	axis_squared.j = axis->j * axis->j;
	axis_squared.k = axis->k * axis->k;
	vector3f_scale(axis, sine, &axis_sine);
	out->forward.i = (1.0f - axis_squared.i) * cosine + axis_squared.i;
	real t = 1.0f - cosine;
	out->forward.j = (axis->j * t) * axis->i;
	out->left.i = out->forward.j - axis_sine.k;
	out->forward.j += axis_sine.k;
	out->left.j = (1.0f - axis_squared.j) * cosine + axis_squared.j;
	real tk = t * axis->k;
	out->forward.k = tk * axis->i;
	out->up.i = out->forward.k + axis_sine.j;
	out->forward.k -= axis_sine.j;
	out->up.k = (1.0f - axis_squared.k) * cosine + axis_squared.k;
	out->left.k = tk * axis->j;
	out->up.j = out->left.k - axis_sine.i;
	out->left.k += axis_sine.i;
}

#endif
