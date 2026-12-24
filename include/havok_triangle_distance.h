// Sphere collision tests use the distance from the sphere's centre to a triangle.
// The caller accounts for both shapes' radii after the query.
#ifndef HAVOK_TRIANGLE_DISTANCE_H
#define HAVOK_TRIANGLE_DISTANCE_H
#include <xmmintrin.h>

// The normal points from the triangle towards the query point. At zero distance on the face,
// it follows the cross product of the edges from corner 1 to corners 0 and 2, in that order.
struct s_havok_point_triangle_distance
{
	__m128 normal;
	float distance;
	char unknown14[0x20 - 0x14];
};

// The four terms from havok_triangle_prepare_barycentric_terms must use the same corner order.
// The query returns 0 for a projection within the face tolerance and 1 for an edge or corner.
int __cdecl havok_triangle_get_point_distance(__m128 const *point, __m128 const *corners, float const *terms, s_havok_point_triangle_distance *out);

// Each barycentric weight that passes the tolerance test sets one bit in the index into choices.
// For corner i, indices[i] gives the previous corner and indices[i + 2] gives the next.
struct s_triangle_corner_tables
{
	signed char choices[8];
	signed char indices[10];
};

extern const s_triangle_corner_tables g_triangle_corner_tables;

#endif
