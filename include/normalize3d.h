/* Scaling a vector and bringing it to unit length, as inline functions that several files use. */

#ifndef NORMALIZE3D_H
#define NORMALIZE3D_H

#include "real_math_types.h"
#include <math.h>

/* Scales v by s into result, which may be v itself. */
static __inline vector3f *vector3f_scale(vector3f const *v, real s, vector3f *result)
{
	result->i = s * v->i;
	result->j = s * v->j;
	result->k = s * v->k;
	return result;
}

/* Scales v to unit length and returns its old length. A vector shorter than 0.0001 is kept and gives 0. */
static __inline real normalize3d(vector3f *v)
{
#if GAME_BUILD
	/* On the PC, dot3f would round the sum before the square root. */
	real m = (real)sqrt(v->i * v->i + v->j * v->j + v->k * v->k);
#else
	real m = (real)sqrt(dot3f(v, v));
#endif
	if (!(fabs(m) < 0.0001f))
		vector3f_scale(v, 1.f / m, v);
	else
		m = 0.f;
	return m;
}

#endif
