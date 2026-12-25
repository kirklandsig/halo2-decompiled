/* Sphere and capsule collision tests measure distances to a triangle's face and edges. */

#ifndef HAVOK_TRIANGLE_DISTANCE_QUERIES_H
#define HAVOK_TRIANGLE_DISTANCE_QUERIES_H

#include <xmmintrin.h>

struct s_havok_triangle_plane_weights;
struct s_havok_triangle_planes;

/* The closest point is the projection onto the line, clamped to the segment. The return value is 8 at the
   start, 4 at the end and 0 between them. A segment of zero length always selects the start. */
long __cdecl havok_segment_find_closest_point(
	__m128 const &point, __m128 const &start, __m128 const &end, __m128 &out);

/* The two edges from corner 1 form the basis for the projected point's barycentric weights. */
void __cdecl havok_triangle_prepare_barycentric_terms(__m128 const *corners, float *out);

void __cdecl havok_triangle_build_plane_matrix(
	__m128 const *corners, s_havok_triangle_plane_weights const *weights, s_havok_triangle_planes *out,
	__m128 *normal);

extern const unsigned short g_havok_box_corner_flip_table[7];

#endif
