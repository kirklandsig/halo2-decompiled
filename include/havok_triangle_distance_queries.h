/* Sphere and capsule tests measure distances to a triangle. Box contacts use a table of corner masks. */

#ifndef HAVOK_TRIANGLE_DISTANCE_QUERIES_H
#define HAVOK_TRIANGLE_DISTANCE_QUERIES_H

#include <xmmintrin.h>

enum { k_havok_box_corner_flip_table_size = 7 };

struct s_havok_triangle_measures;

/* Each of the first three columns holds one coordinate of the three edge normals and the face normal.
   The last column adds the offset for the edge opposite corner zero. */
struct s_havok_triangle_plane_column
{
	__m128 value;

	void set_cross(__m128 const &a, __m128 const &b);
};

struct s_havok_triangle_planes
{
	s_havok_triangle_plane_column columns[4];

	s_havok_triangle_plane_column &column(int index) { return columns[index]; }
};

/* Box contact tests XOR these masks with a corner key. The zero mask includes the starting corner. */
extern const unsigned short g_havok_box_corner_flip_table[k_havok_box_corner_flip_table_size];

/* The closest point is the projection onto the line, clamped to the segment. The return value is 8 at the
   start, 4 at the end and 0 between them. A segment of zero length always selects the start. */
long __cdecl havok_segment_find_closest_point(
	__m128 const &point, __m128 const &start, __m128 const &end, __m128 &out);

/* For edges from corner 1 to corners 0 and 2, write their squared lengths and dot product, all
   divided by the squared cross product length. The fourth float is the reciprocal of twice the
   area. Supply a triangle of nonzero area. */
void __cdecl havok_triangle_prepare_barycentric_terms(__m128 const *corners, float *out);

/* Builds a matrix that converts an offset from corner 0 into four signed distances.
   The first three measure distance to the edges opposite corners 0, 1 and 2. Positive means outside.
   The fourth gives height along the unit face normal, which the function also writes to normal. */
void __cdecl havok_triangle_build_plane_matrix(
	__m128 const *corners, s_havok_triangle_measures const *measures, s_havok_triangle_planes *out,
	__m128 *normal);

#endif
