/* Sphere and capsule tests use these functions to measure distances to a triangle or find the closest
   point on a line segment. Box contacts use a table of corner masks. */

#ifndef PHYSLIB_TRIANGLE_DISTANCE_QUERIES_H
#define PHYSLIB_TRIANGLE_DISTANCE_QUERIES_H

#include <xmmintrin.h>

enum { k_physlib_box_corner_flip_table_size = 7 };

struct s_physlib_triangle_measures;

/* One column of the matrix in s_physlib_triangle_planes. */
struct s_physlib_triangle_plane_column
{
	__m128 value;

	void set_cross(__m128 const &a, __m128 const &b);
};

/* The matrix that physlib_triangle_build_plane_matrix makes. It converts an offset from corner 0 into the signed
   distances from the three edges and the height above the face.
   Each of the first three columns holds one coordinate of the three edge normals and the face normal.
   The last column adds the offset for the edge opposite corner zero. */
struct s_physlib_triangle_planes
{
	s_physlib_triangle_plane_column columns[4];

	s_physlib_triangle_plane_column &column(int index) { return columns[index]; }
};

/* Box contact tests XOR these masks with a box corner key, where bits 4 to 6 select the x, y and z sides.
   The zero mask includes the starting corner. */
extern const unsigned short g_physlib_box_corner_flip_table[k_physlib_box_corner_flip_table_size];

/* Writes to out the point on the segment closest to point, clamping the line projection to the segment.
   Returns k_second_segment_start_flag (8) at the start, k_second_segment_end_flag (4) at the end and 0 between
   them. The flags are in physlib_segment_closest_points.h. A segment of zero length always selects the start. */
long __cdecl physlib_segment_find_closest_point(
	__m128 const &point, __m128 const &start, __m128 const &end, __m128 &out);

/* Writes to out three terms for locating a projected point on the triangle and one for the unit face normal.
   The point has three barycentric weights, one per corner. They sum to one.
   A negative weight puts the point beyond the edge opposite that corner.
   For the edges from corner 1 to corners 0 and 2, the first three floats are their squared
   lengths and dot product, all divided by the squared cross product length.
   The fourth float is the reciprocal of twice the area. It scales the cross product to unit length.
   Supply a triangle of nonzero area. */
void __cdecl physlib_triangle_prepare_barycentric_terms(__m128 const *corners, float *out);

/* Builds a matrix that converts an offset from corner 0 into four signed distances.
   The first three measure distance to planes through the edges opposite corners 0, 1 and 2.
   Each plane is perpendicular to the triangle's face. Positive means outside that edge.
   The fourth gives height along the unit face normal, which the function also writes to normal.
   Supply measures from physlib_triangle_get_normalization_factors for the same triangle in the same
   corner order. */
void __cdecl physlib_triangle_build_plane_matrix(
	__m128 const *corners, s_physlib_triangle_measures const *measures, s_physlib_triangle_planes *out,
	__m128 *normal);

#endif
