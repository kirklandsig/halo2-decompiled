/* Scaling and normalizing a direction stored as a pair of coordinates.
   The corresponding operations on vector2f are in vector2f_normalize.h. */

#ifndef POINT2F_NORMALIZE_H
#define POINT2F_NORMALIZE_H

#include "base_definitions.h"
#include "real_math_types.h"
#include <math.h>

#define k_minimum_planar_length 0.0001f

/* Multiplies both coordinates by scale, writes them to result and returns result.
   The input vector itself may serve as result. */
PRIVATE inline point2f *planar_scale(point2f const *vector, real scale, point2f *result)
{
	result->x = scale * vector->x;
	result->y = scale * vector->y;
	return result;
}

/* Scales the vector in place to length 1 and returns its old length.
   Below the minimum length the vector stays unchanged and the result is zero. */
PRIVATE inline real planar_normalize(point2f *vector)
{
	real length = (real)sqrt(vector->x * vector->x + vector->y * vector->y);
	if (!(fabs(length) < k_minimum_planar_length))
		planar_scale(vector, 1.f / length, vector);
	else
		length = 0.f;
	return length;
}

#endif
