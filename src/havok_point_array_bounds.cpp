// @flags /O2 /GL-
// Havok (third-party physics library): the bounding box of a strided array
// of points.
#include <xmmintrin.h>

struct s_havok_point_array_bounds
{
	__m128 lower;
	__m128 upper;
};

inline float havok_point_bounds_max(float a, float b)
{
	return a > b ? a : b;
}

inline float havok_point_bounds_min(float a, float b)
{
	return a < b ? a : b;
}

// the box starts as the first point (fourth float 0) and grows to take in
// every point, stride bytes apart
// @retail 0x2fe730
void __cdecl havok_compute_strided_point_bounds(const void *points, long count, long stride, void *output)
{
	float const *point = (float const *)points;
	s_havok_point_array_bounds &out = *(s_havok_point_array_bounds *)output;
	out.lower.m128_f32[0] = point[0];
	out.lower.m128_f32[1] = point[1];
	out.lower.m128_f32[2] = point[2];
	out.lower.m128_f32[3] = 0.0f;
	out.upper = out.lower;
	for (long i = 0; i < count; i++)
	{
		out.upper.m128_f32[0] = havok_point_bounds_max(out.upper.m128_f32[0], point[0]);
		out.upper.m128_f32[1] = havok_point_bounds_max(out.upper.m128_f32[1], point[1]);
		out.upper.m128_f32[2] = havok_point_bounds_max(out.upper.m128_f32[2], point[2]);
		out.lower.m128_f32[0] = havok_point_bounds_min(out.lower.m128_f32[0], point[0]);
		out.lower.m128_f32[1] = havok_point_bounds_min(out.lower.m128_f32[1], point[1]);
		out.lower.m128_f32[2] = havok_point_bounds_min(out.lower.m128_f32[2], point[2]);
		point = (float const *)((char const *)point + stride);
	}
}
