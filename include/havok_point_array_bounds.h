/* This query finds the axis-aligned bounds of points stored at a fixed byte stride. */

#ifndef HAVOK_POINT_ARRAY_BOUNDS_H
#define HAVOK_POINT_ARRAY_BOUNDS_H

/* The first point must be readable even when the count is zero. Both corners keep a zero in their fourth
   component. */
void __cdecl havok_compute_strided_point_bounds(const void *points, long count, long stride, void *output);

#endif
