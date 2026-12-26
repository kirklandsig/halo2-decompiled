/* This query finds the axis-aligned bounds of points stored at a fixed byte stride. */

#ifndef HAVOK_POINT_ARRAY_BOUNDS_H
#define HAVOK_POINT_ARRAY_BOUNDS_H

#include <xmmintrin.h>

struct s_havok_point_array_bounds
{
	__m128 lower;
	__m128 upper;
};

/* Read three floats per point. Even at count zero the first point supplies both initial corners.
   Write two four-float vectors to output, lower then upper, each with zero in w. */
void __cdecl havok_compute_strided_point_bounds(const void *points, long count, long stride, void *output);

#endif
