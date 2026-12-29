/* The convex search reduces an edge and a triangle or two triangles to their closest features. */

#ifndef PHYSLIB_CONVEX_FEATURE_REDUCTION_H
#define PHYSLIB_CONVEX_FEATURE_REDUCTION_H

#include <xmmintrin.h>
#include "physlib_shape_type_names.h"
#include "layout_checks.h"

enum { k_segment_endpoint_count = 2 };

enum e_segment_triangle_result
{
	_segment_triangle_result_dropped_endpoint = 0,
	_segment_triangle_result_crossing = 1,
	_segment_triangle_result_dropped_corner = 2
};

/* The segment and triangle test computes the triangle's plane when value is true. Otherwise it reuses the saved
   normal and the first endpoint's edge tests. Callers construct the wrapper in place to match the original's code. */
struct s_physlib_recompute_plane_flag
{
	s_physlib_recompute_plane_flag(bool recompute_plane) : value(recompute_plane) {}
	s_physlib_recompute_plane_flag(s_physlib_recompute_plane_flag const &other) : value(other.value) {}
	bool value;
};

struct s_physlib_oriented_triangle
{
	__m128 vertices[k_physlib_triangle_corner_count];
	__m128 fourth_vertex; /* The search keeps up to four vertices of a feature. A triangle leaves this one alone. */
	__m128 first_source;
	__m128 second_source;
};

struct s_physlib_search_segment;
struct s_physlib_triangle_with_sources;

/* Compares both features in the first shape's frame. a holds the working vertices of the first shape and b those
   of the second. source_b keeps the vertices of b in the second shape's own frame, with their IDs in the fourth
   lane. Each moves together with its vertex in b.
   This is a partial view of s_physlib_convex_search_features in physlib_convex_search.h.
   Reduction reads the counts as longs and needs at most three corners of either feature. It reaches source_a
   only through the segment or triangle that starts at a. */
class c_physlib_convex_feature_reducer
{
public:
	long first_vertex_count;
	long second_vertex_count;
	char previous_b_and_options[8];
	long restricted_side; /* 1 stops additions to the first feature, -1 to the second, 0 allows both */
	char unknown14[0x20 - 0x14];
	__m128 a[k_physlib_triangle_corner_count];
	char fourth_vertex_a_and_source_a[0xa0 - 0x50];
	__m128 b[k_physlib_triangle_corner_count];
	__m128 fourth_vertex_b; /* Reduction leaves the fourth vertices alone. */
	__m128 source_b[k_physlib_triangle_corner_count];
	__m128 fourth_source_b;
	__m128 normal;
	char closest_points[0x160 - 0x130];
	union
	{
		__m128 edge_dots;
		float edge_dot[4];
	};

	/* Returns a mask of the triangle edges that enclose the projected point and replaces the saved
	   edge tests. Bit i represents the edge opposite corner i. A nonzero orient saves the face normal.
	   If all three bits are set, it also reverses the triangle when necessary to point the normal
	   from the first shape toward the second. */
	int physlib_convex_test_triangle_edges(__m128 const *point, s_physlib_oriented_triangle *triangle, int orient);

	/* Tests whether the segment crosses the interior of the triangle. If not, it drops a segment endpoint or
	   a triangle corner and decrements that count. A crossing leaves both counts alone.
	   Returns e_segment_triangle_result. recompute_plane requests a fresh plane test, otherwise the saved normal and
	   edge tests are reused. segment_side is 1 for the first shape's edge, -1 for the second. It goes into
	   restricted_side when the reused tests keep only the second endpoint. */
	int physlib_convex_reduce_segment_triangle(s_physlib_search_segment *segment,
		s_physlib_triangle_with_sources *triangle, int *endpoint_count, int *triangle_corner_count,
		s_physlib_recompute_plane_flag recompute_plane, long segment_side);

	/* Keeps a vertex and the opposite face when possible, otherwise the closest two edges. */
	void physlib_convex_reduce_feature_pair();
};

CHECK_OFFSET(c_physlib_convex_feature_reducer, a, 0x20);
CHECK_OFFSET(c_physlib_convex_feature_reducer, b, 0xa0);
CHECK_OFFSET(c_physlib_convex_feature_reducer, source_b, 0xe0);
CHECK_OFFSET(c_physlib_convex_feature_reducer, normal, 0x120);
CHECK_OFFSET(c_physlib_convex_feature_reducer, edge_dots, 0x160);
CHECK_SIZE(c_physlib_convex_feature_reducer, 0x170);

#endif
