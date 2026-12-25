/* When the tree comes first, these queries exchange the bodies so the search can test the other shape
   against the tree's children. */

#ifndef HAVOK_TREE_SWAPPED_DISTANCE_AND_CAST_H
#define HAVOK_TREE_SWAPPED_DISTANCE_AND_CAST_H

struct s_havok_child_query_body;
struct s_havok_distance_query_input;

/* The value parameter holds the caller's point collector. The wrapper moves each point along its normal by
   the separation and reverses the normal before passing the result on. */
void __cdecl havok_tree_query_closest_points_swapped(
	s_havok_child_query_body const *a, s_havok_child_query_body const *b,
	s_havok_distance_query_input const *input, long value);

/* The other shape moves in the opposite direction through the tree. Both collectors shift each point by
   the original direction times the fourth component of the reported position. */
void __cdecl havok_tree_query_linear_cast_swapped(
	void const *a, void const *b, void const *input, void *collector, void *second_collector);

#endif
