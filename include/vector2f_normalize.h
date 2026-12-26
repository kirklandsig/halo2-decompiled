/* Scales a planar vector, and makes it unit length. point2f_normalize.h has the same two functions for a
   planar vector that is held in a point2f. */

#ifndef VECTOR2F_NORMALIZE_H
#define VECTOR2F_NORMALIZE_H

#include "vector_magnitudes.h"

/* The output may be the input vector itself. */
static inline void planar_scale(vector2f const *vector, real scale, vector2f *out)
{
	out->i = scale * vector->i;
	out->j = scale * vector->j;
}

/* Returns the original length and scales the vector to unit length. A vector shorter than 0.0001
   stays unchanged and returns 0. */
static inline real planar_normalize(vector2f *vector)
{
	real magnitude = magnitude2d(vector);

	if (fabs(magnitude) < k_minimum_normalizable_length)
		return 0.0f;
	planar_scale(vector, 1.0f / magnitude, vector);
	return magnitude;
}

#endif
