/* Scaling a direction or turning it into a unit vector while measuring its length. */

#ifndef NORMALIZE3D_H
#define NORMALIZE3D_H

#include "real_math_types.h"
#include <math.h>

#define k_minimum_normalizable_length 0.0001f

/* Multiplies the vector by scale, stores the product in result and returns result.
   result may be the input vector itself. */
static __inline vector3f *vector3f_scale(vector3f const *vector, real scale, vector3f *result)
{
	result->i = scale * vector->i;
	result->j = scale * vector->j;
	result->k = scale * vector->k;
	return result;
}

/* Scales the vector to unit length and returns its old length. If the length is below
   k_minimum_normalizable_length, leaves the vector unchanged and returns 0. */
static __inline real normalize3d(vector3f *vector)
{
#if GAME_BUILD
	/* On the PC, dot3f would round the sum before the square root. */
	real m = (real)sqrt(vector->i * vector->i + vector->j * vector->j + vector->k * vector->k);
#else
	real m = (real)sqrt(dot3f(vector, vector));
#endif
	if (!(fabs(m) < k_minimum_normalizable_length))
		vector3f_scale(vector, 1.f / m, vector);
	else
		m = 0.f;
	return m;
}

#endif
