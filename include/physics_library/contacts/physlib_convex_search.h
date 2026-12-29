/* The physics library searches for the closest features of two convex shapes. The pair saves vertex IDs between
   queries. */

#ifndef PHYSLIB_CONVEX_SEARCH_H
#define PHYSLIB_CONVEX_SEARCH_H

#include <xmmintrin.h>
#include "layout_checks.h"
#include "physlib_segment_closest_points.h"

enum { k_feature_pair_max_vertex_count = 4 };

enum e_convex_search_result
{
	_convex_search_result_ok = 0,
	_convex_search_result_skipped_penetration = 3
};

class c_physlib_pair_support_shape;
struct c_query_transform;
struct s_physlib_pair_search_triangle;

/* The pair stores vertex IDs from the first shape followed by those from the second, in four slots.
   first_count and second_count give each shape's share of the slots.
   Unused IDs start at k_physlib_unused_vertex_id (0xffff). The search reads and writes both counts as bytes. */
struct s_physlib_convex_search_state
{
	unsigned short vertex_id_0;
	unsigned short vertex_id_1;
	unsigned short vertex_id_2;
	unsigned short vertex_id_3;
	signed char first_count;
	signed char second_count;

	/* A limit of -1 means this shape imposes no vertex limit of its own.
	   The two features together can still save at most four vertices. */
	signed char first_vertex_limit;
	signed char second_vertex_limit;

	/* Starts the search with one support vertex from each shape. A support vertex lies farthest
	   along a chosen direction. The transform takes the second shape into the first frame. */
	void start(c_physlib_pair_support_shape const *first, c_physlib_pair_support_shape const *second,
		c_query_transform const *transform);

	/* Starts with one support vertex from the first shape and all three corners of the second.
	   Corner IDs are byte offsets from the first corner. */
	void physlib_convex_start_triangle_search(c_physlib_pair_support_shape const *first,
		s_physlib_pair_search_triangle const *triangle, c_query_transform const *transform);
};

CHECK_SIZE(s_physlib_convex_search_state, 0xc);

/* A support query writes a vertex and its ID into one vector. The low 16 bits of the fourth lane hold the ID. */
union s_physlib_tagged_support_vertex
{
	__m128 point;
	struct
	{
		float xyz[3];
		unsigned short id;
	} vertex;
};

/* The first three lanes hold the unit normal in the first shape's frame on success. A separating normal
   points from the first shape toward the second. If the penetration search returns just one vertex pair,
   the feature search uses positive x instead. The fourth lane holds the signed distance in world units before
   subtracting
   either shape's radius. */
struct s_physlib_convex_search_result
{
	__m128 normal_and_distance;
};

/* A feature is a point, edge, triangle or tetrahedron formed by the vertices under consideration.
   The caller keeps this workspace in c_physlib_convex_feature_search. The search compares a and b
   in the first shape's frame. It reads vertex IDs from a and source_b because transforming the
   second shape's vertices into b overwrites their fourth lanes. Moving a vertex of b also moves
   its original in source_b. The first shape already uses this frame and needs no copy in source_a.
   c_physlib_convex_feature_reducer reads the counts as longs and the first three vertices of each feature. */
struct s_physlib_convex_search_features
{
	int first_vertex_count;
	int second_vertex_count;
	int previous_b; /* second count after the previous reduction */
	bool skips_penetration_search; /* report overlap without searching for penetration depth */
	char unknown_d[3];
	long restricted_side; /* 1 stops additions to the first feature, -1 to the second, 0 allows both */
	char unknown_14[12];
	__m128 a[k_feature_pair_max_vertex_count];
	__m128 source_a[k_feature_pair_max_vertex_count];
	__m128 b[k_feature_pair_max_vertex_count];
	__m128 source_b[k_feature_pair_max_vertex_count];
	__m128 normal; /* separating direction before normalization */
	s_physlib_segment_closest_points closest;
	__m128 edge_dots; /* triangle edge tests */
};

/* Searches for the closest features of two convex shapes in the workspace that it inherits.
   The caller sets skips_penetration_search before asking for the closest features. */
class __declspec(align(16)) c_physlib_convex_feature_search : public s_physlib_convex_search_features
{
public:
	/* Finds the closest features and writes their separating normal and signed distance to closest.
	   Transforms the second shape into the first shape's space and updates the cached vertices in state.
	   Returns 0 on success, 1 if the hull used to measure penetration lacks room for the next vertex
	   or its faces, 2 if penetration fails or 3 if the search skips a needed penetration test.
	   The pair accepts a closest point only on status 0. */
	int physlib_convex_find_closest_features(
		c_physlib_pair_support_shape const *first_shape, c_physlib_pair_support_shape const *second_shape,
		c_query_transform const *transform, s_physlib_convex_search_state *state,
		s_physlib_convex_search_result *closest);

	/* Refine the overlapping features in the workspace and return the penetration solver status
	   (0, 1 or 2 above). The state argument is unused. */
	int physlib_convex_find_penetration_features(
		c_physlib_pair_support_shape const *first_shape, c_physlib_pair_support_shape const *second_shape,
		c_query_transform const *transform, s_physlib_convex_search_state *state);
};

CHECK_SIZE(c_physlib_convex_feature_search, 0x170);

#endif
