/* This query finds the axis-aligned bounds of points stored at a fixed byte stride. */

#ifndef PHYSLIB_POINT_ARRAY_BOUNDS_H
#define PHYSLIB_POINT_ARRAY_BOUNDS_H

#include <xmmintrin.h>
#include "physlib_query_transform.h"

/* Writes the lower and upper corners of the axis-aligned bounds.
   Each point supplies three floats. Even at count zero the first point supplies both initial corners.
   Both corners have zero in w. */
void __cdecl physlib_compute_strided_point_bounds(
	const void *points, long count, long stride, s_physlib_bounds *output);

#endif
