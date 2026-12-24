/* Scales a planar vector that is held in a point2f, and makes it unit length. vector2f_normalize.h has the
   same two functions for a vector2f. */

#ifndef POINT2F_NORMALIZE_H
#define POINT2F_NORMALIZE_H

#include "base_definitions.h"
#include "real_math_types.h"
#include <math.h>

/* puts v times s into result, which may be v itself; vector3f_scale does the same in space */
PRIVATE inline point2f *planar_scale(point2f const *v, real s, point2f *result)
{
	result->x = s * v->x;
	result->y = s * v->y;
	return result;
}

/* scales v to unit length and returns its old length; a vector shorter than 0.0001 stays as it is and gives
   0. normalize3d does the same in space */
PRIVATE inline real planar_normalize(point2f *v)
{
	real m = (real)sqrt(v->x * v->x + v->y * v->y);
	if (!(fabs(m) < 0.0001f))
		planar_scale(v, 1.f / m, v);
	else
		m = 0.f;
	return m;
}

#endif
