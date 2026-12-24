#ifndef HAVOK_TRIANGLE_DISTANCE_H
#define HAVOK_TRIANGLE_DISTANCE_H
// Havok (third-party physics library): the closest point of a triangle to a
// point, from the triangle's corners and the terms that solve for a point's
// weights in its plane (havok_triangle_prepare_barycentric_terms).
#include <xmmintrin.h>

// the direction from the triangle to the point, and the distance between them
struct s_havok_point_triangle_distance
{
	__m128 normal;
	float distance;
	char unknown14[0x20 - 0x14];
};

// a status for which part of the triangle is closest
int __cdecl havok_triangle_get_point_distance(__m128 const *point, __m128 const *corners, float const *terms, s_havok_point_triangle_distance *out);

struct s_triangle_corner_tables
{
	signed char choices[8];
	signed char indices[10];
};

extern const s_triangle_corner_tables g_triangle_corner_tables;

#endif
