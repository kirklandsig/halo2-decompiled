/* Scales a planar vector, and makes it unit length. point2f_normalize.h has the same two functions for a
   planar vector that is held in a point2f. */

#ifndef VECTOR2F_NORMALIZE_H
#define VECTOR2F_NORMALIZE_H

#include "vector_magnitudes.h"

/* out may be the vector itself */
static inline void planar_scale(vector2f const *vector, real scale, vector2f *out)
{
	out->i = scale * vector->i;
	out->j = scale * vector->j;
}

/* makes the vector unit length and returns the length it had; a vector shorter than 0.0001 stays as it is
   and gives 0 */
static inline real planar_normalize(vector2f *vector)
{
	real magnitude = magnitude2d(vector);

	if (fabs(magnitude) < 0.0001f)
		return 0.0f;
	planar_scale(vector, 1.0f / magnitude, vector);
	return magnitude;
}

#endif
