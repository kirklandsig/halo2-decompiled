// @flags /O2 /GL-
// This query finds the axis-aligned bounds of points stored at a fixed byte stride.
#include <xmmintrin.h>
#include "physlib_point_array_bounds.h"

inline float physlib_point_bounds_max(float a, float b)
{
	return a > b ? a : b;
}

inline float physlib_point_bounds_min(float a, float b)
{
	return a < b ? a : b;
}

// Writes the minimum and maximum coordinates of the points along each axis.
// The first point must be readable even when the count is zero.
// Both corners keep a zero in their fourth component.
// @retail 0x2fe730
void __cdecl physlib_compute_strided_point_bounds(
	const void *points, long count, long stride, s_physlib_bounds *output)
{
	float const *point = (float const *)points;
	s_physlib_bounds &out = *output;
	out.lower.m128_f32[0] = point[0];
	out.lower.m128_f32[1] = point[1];
	out.lower.m128_f32[2] = point[2];
	out.lower.m128_f32[3] = 0.0f;
	out.upper = out.lower;
	for (long i = 0; i < count; i++)
	{
		out.upper.m128_f32[0] = physlib_point_bounds_max(out.upper.m128_f32[0], point[0]);
		out.upper.m128_f32[1] = physlib_point_bounds_max(out.upper.m128_f32[1], point[1]);
		out.upper.m128_f32[2] = physlib_point_bounds_max(out.upper.m128_f32[2], point[2]);
		out.lower.m128_f32[0] = physlib_point_bounds_min(out.lower.m128_f32[0], point[0]);
		out.lower.m128_f32[1] = physlib_point_bounds_min(out.lower.m128_f32[1], point[1]);
		out.lower.m128_f32[2] = physlib_point_bounds_min(out.lower.m128_f32[2], point[2]);
		point = (float const *)((char const *)point + stride);
	}
}
