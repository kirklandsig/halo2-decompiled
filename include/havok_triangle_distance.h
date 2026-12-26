/* Sphere collision tests use the distance from the sphere's centre to a triangle. The caller accounts for
   both shapes' radii after the query. */

#ifndef HAVOK_TRIANGLE_DISTANCE_H
#define HAVOK_TRIANGLE_DISTANCE_H

#include <xmmintrin.h>

/* The normal points from the triangle towards the query point. At zero distance on the face, it follows
   the cross product of the edges from corner 1 to corners 0 and 2, in that order. */
struct s_havok_point_triangle_distance
{
	__m128 normal;
	float distance;
	char unknown14[0x20 - 0x14];
};

/* A bit per weight selects a corner and its two edges, or a negative code for one edge.
   Add eight to a negative code before looking up its endpoints at i and i + 2. With no
   weights inside, both indices select corner zero. */
struct s_triangle_corner_tables
{
	enum
	{
		k_weight_mask_count = 8,
		k_corner_index_count = k_weight_mask_count + 2
	};

	signed char choices[k_weight_mask_count];
	signed char indices[k_corner_index_count];
};

extern const s_triangle_corner_tables g_triangle_corner_tables;

/* Keep the corner order used by havok_triangle_prepare_barycentric_terms. Writes distance and normal to out.
   Returns 0 for a face projection (a margin of 0.001 on each weight), 1 for an edge or corner. */
int __cdecl havok_triangle_get_point_distance(__m128 const *point, __m128 const *corners, float const *terms,
	s_havok_point_triangle_distance *out);

#endif
