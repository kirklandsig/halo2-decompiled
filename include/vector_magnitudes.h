/* The planar vector type, its length, and the scaling to unit length. */

#ifndef VECTOR_MAGNITUDES_H
#define VECTOR_MAGNITUDES_H

#include "real_math_types.h"
#include <math.h>

union vector2f
{
	real n[2];
	struct { real i, j; };
};

inline real magnitude2d(vector2f const *v)
{
	return (real)sqrt(v->i * v->i + v->j * v->j);
}

/* Returns the original length and scales the vector to unit length. A vector shorter than 0.0001
   stays unchanged and returns 0. */
inline real normalize2d_fast(vector2f *v)
{
	real magnitude = magnitude2d(v);

	if (fabs(magnitude) < 0.0001f)
		return 0.0f;

	real scale = 1.0f / magnitude;

	v->i *= scale;
	v->j *= scale;
	return magnitude;
}

#endif
