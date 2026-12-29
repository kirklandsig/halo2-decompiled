/* Sphere collision tests use the distance from the sphere's center to a triangle. The caller accounts for
   both shapes' radii after the query. */

#ifndef PHYSLIB_TRIANGLE_DISTANCE_H
#define PHYSLIB_TRIANGLE_DISTANCE_H

#include <xmmintrin.h>

/* The normal points from the triangle towards the query point. At zero distance on the face, it follows
   the cross product of the edges from corner 1 to corners 0 and 2, in that order. */
struct s_physlib_point_triangle_distance
{
	__m128 normal;
	float distance;
	char padding_after_distance[0x20 - 0x14];
};

/* These tables select edges to test when the projected point falls outside the face tolerance.
   Three barycentric weights locate the projected point. A negative weight puts it beyond the edge
   opposite that corner. A three-bit mask indexes choices.
   Bit n is set when corner n's weight passes the tolerance test. With one bit set, choices gives
   the corner whose two edges to test. With two bits set, add eight to the negative choice to get i.
   The edge joins indices[i] and indices[i + 2]. With no bits set, both indices select corner 0.
   All three bits skip the table. */
struct s_triangle_corner_tables
{
	enum
	{
		k_weight_mask_count = 8,
		k_all_corner_weights = k_weight_mask_count - 1,
		k_corner_index_count = k_weight_mask_count + 2
	};

	signed char choices[k_weight_mask_count];
	signed char indices[k_corner_index_count];
};

extern const s_triangle_corner_tables g_triangle_corner_tables;

/* Writes the distance and normal from the triangle to the point.
   Supply three corners of a triangle with nonzero area and the four floats from
   physlib_triangle_prepare_barycentric_terms in the same corner order.
   Returns 0 if all three weights are greater than -0.001, so a point just outside can count as a face
   projection. Returns 1 for an edge or corner. */
int __cdecl physlib_triangle_get_point_distance(__m128 const *point, __m128 const *corners, float const *terms,
	s_physlib_point_triangle_distance *out);

#endif
