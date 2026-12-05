/* POINT2F_NORMALIZE.H: a planar point scaled, and made unit length through
   that scale; src/unknown_0a76b0.cpp (0xedff0) and src/unknown_29ab90.cpp
   (0x29ab90) share them, so they live here. The vector2f pair is in
   vector2f_normalize.h. */

#ifndef POINT2F_NORMALIZE_H
#define POINT2F_NORMALIZE_H

#include "unknown_11c920.h"
#include "unknown_0259d0.h"
#include <math.h>

/* v scaled by s into result (v and result may be the same point): the planar
   counterpart of vector3f_scale */
PRIVATE inline point2f *planar_scale(point2f const *v, real s, point2f *result)
{
	result->x = s * v->x;
	result->y = s * v->y;
	return result;
}

/* scales v to unit length and returns its old length, or 0 for a vector too
   short to normalize: the planar counterpart of normalize3d */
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
