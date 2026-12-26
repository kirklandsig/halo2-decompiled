/* Havok searches for the closest features of two convex shapes. The pair saves vertex IDs between queries. */

#ifndef HAVOK_CONVEX_SEARCH_H
#define HAVOK_CONVEX_SEARCH_H

#include <xmmintrin.h>
#include "layout_checks.h"

enum { k_havok_vertex_count_bytes = 0xc };

class c_havok_pair_support_shape;
struct c_query_transform;
struct s_havok_convex_search_state;

/* The first three lanes hold the unit normal in the first shape's frame. The fourth holds
   the signed distance in world units before subtracting either shape's radius. */
struct s_havok_convex_search_result
{
	__m128 normal_and_distance;
};

/* The caller keeps this workspace on the stack. The search reads it as s_havok_convex_search_features. */
class __declspec(align(16)) c_havok_convex_feature_search
{
public:
	char vertex_counts[k_havok_vertex_count_bytes]; /* Counts for both shapes and the previous count for B. */
	bool skips_penetration_search; /* Set for overlap tests that need no penetration depth. */
	char unknownd[0x170 - 0xd]; /* Includes the vertices, separating normal and scratch space. */

	/* Transform the second shape into the first shape's space and update the cached vertices in state.
	   Returns 0 on success, 1 if the penetration hull filled, 2 if penetration failed or 3 if a
	   needed penetration test was skipped. The pair accepts a closest point only on status 0. */
	int havok_convex_find_closest_features(
		c_havok_pair_support_shape const *first_shape, c_havok_pair_support_shape const *second_shape,
		c_query_transform const *transform, s_havok_convex_search_state *state,
		s_havok_convex_search_result *closest);

	/* Refine the overlapping features in the workspace and return the penetration solver status
	   (0, 1 or 2 above). The state argument is unused. */
	int havok_convex_find_penetration_features(
		c_havok_pair_support_shape const *first_shape, c_havok_pair_support_shape const *second_shape,
		c_query_transform const *transform, s_havok_convex_search_state *state);
};

CHECK_SIZE(c_havok_convex_feature_search, 0x170);

#endif
