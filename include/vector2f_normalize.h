/* Scaling and normalizing horizontal directions for vehicle steering and aiming.
   point2f_normalize.h has the corresponding operations on point2f. */

#ifndef VECTOR2F_NORMALIZE_H
#define VECTOR2F_NORMALIZE_H

#include "vector_magnitudes.h"

/* Multiplies both components by scale and writes them to out, which may be the input vector itself. */
static inline void planar_scale(vector2f const *vector, real scale, vector2f *out)
{
	out->i = scale * vector->i;
	out->j = scale * vector->j;
}

/* Scales the vector to unit length and returns its original length. A vector shorter than 0.0001
   stays unchanged and returns 0. normalize2d_fast in vector_magnitudes.h does the same with the
   scaling written out. */
static inline real planar_normalize(vector2f *vector)
{
	real magnitude = magnitude2d(vector);

	if (fabs(magnitude) < k_minimum_normalizable_length)
		return 0.0f;
	planar_scale(vector, 1.0f / magnitude, vector);
	return magnitude;
}

#endif
