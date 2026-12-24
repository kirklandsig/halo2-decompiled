#ifndef AXIS_ROTATION_H
#define AXIS_ROTATION_H

/* Turns a vector about a unit axis by an angle given as its sine and cosine. The two functions do the same
   and only read the vector in another order: both exist to match the original's code. */

#include "real_math_types.h"

static inline void vector3d_rotate_about_axis(vector3f *vector, vector3f const *axis, real sine, real cosine)
{
	real vector_k = vector->k;
	real projection = (vector->i * axis->i + vector->j * axis->j + vector_k * axis->k) * (1.f - cosine);
	real cross_i = vector->j * axis->k - vector_k * axis->j;
	real cross_j = vector_k * axis->i - vector->i * axis->k;
	real cross_k = vector->i * axis->j - vector->j * axis->i;
	vector->i = vector->i * cosine + projection * axis->i - cross_i * sine;
	vector->j = vector->j * cosine + projection * axis->j - cross_j * sine;
	vector->k = vector_k * cosine + projection * axis->k - cross_k * sine;
}

static inline void vector3f_rotate_about_axis(vector3f *v, vector3f const *axis, real sine, real cosine)
{
	real projection = (axis->i * v->i + axis->j * v->j + axis->k * v->k) * (1.f - cosine);
	real cross_i = v->j * axis->k - v->k * axis->j;
	real cross_j = v->k * axis->i - v->i * axis->k;
	real cross_k = v->i * axis->j - v->j * axis->i;
	v->i = v->i * cosine + projection * axis->i - cross_i * sine;
	v->j = v->j * cosine + projection * axis->j - cross_j * sine;
	v->k = v->k * cosine + projection * axis->k - cross_k * sine;
}

#endif
