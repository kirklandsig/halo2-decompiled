/* Find the closest points on two segments. Each direction is the full displacement from start to end. */

#ifndef PHYSLIB_SEGMENT_CLOSEST_POINTS_H
#define PHYSLIB_SEGMENT_CLOSEST_POINTS_H

#include <xmmintrin.h>

#define k_first_segment_end_flag 1
#define k_first_segment_start_flag 2
#define k_second_segment_end_flag 4
#define k_second_segment_start_flag 8

/* Compare the product of the squared direction lengths with the square of their dot product.
   The lines count as parallel when the absolute difference is at most this share (2^-20) of the sum. */
#define k_parallel_determinant_ratio 9.5367431640625e-7f

// The offset points from the second closest point to the first. Its squared length uses only x, y and z.
struct s_physlib_segment_closest_points
{
	__m128 first_point;
	__m128 offset;
	float distance_squared;
};

/* Write the first point, the offset from the second to the first and the squared length of that offset in 3D.
   The endpoint flags above mark where the points are clamped. Zero means both points are interior. */
int __cdecl physlib_segments_find_closest_points(
	__m128 const *first_start, __m128 const *first_direction, __m128 const *second_start,
	__m128 const *second_direction, s_physlib_segment_closest_points *result);

#endif
