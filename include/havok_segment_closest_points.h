/* Havok finds the closest points on two finite segments. */

#ifndef HAVOK_SEGMENT_CLOSEST_POINTS_H
#define HAVOK_SEGMENT_CLOSEST_POINTS_H

#include <xmmintrin.h>

struct s_havok_segment_closest_points;

/* The return bits mark clamped endpoints. Values 1 and 2 mark the first segment's end and start, and 4 and
   8 mark the second segment's end and start. Zero means neither fraction was clamped. */
int __cdecl havok_segments_find_closest_points(
	__m128 const *first_start, __m128 const *first_direction, __m128 const *second_start,
	__m128 const *second_direction, s_havok_segment_closest_points *result);

#endif
