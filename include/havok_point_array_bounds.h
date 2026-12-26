/* This query finds the axis-aligned bounds of points stored at a fixed byte stride. */

#ifndef HAVOK_POINT_ARRAY_BOUNDS_H
#define HAVOK_POINT_ARRAY_BOUNDS_H

#include <xmmintrin.h>
#include "havok_query_transform.h"

/* Writes the lower and upper corners of the axis-aligned bounds.
   Each point supplies three floats. Even at count zero the first point supplies both initial corners.
   Both corners have zero in w. */
void __cdecl havok_compute_strided_point_bounds(
	const void *points, long count, long stride, s_havok_bounds *output);

#endif
