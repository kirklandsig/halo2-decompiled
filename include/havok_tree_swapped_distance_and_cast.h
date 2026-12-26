/* When the tree comes first, these queries exchange the bodies so the search can test the other shape
   against the tree's children. */

#ifndef HAVOK_TREE_SWAPPED_DISTANCE_AND_CAST_H
#define HAVOK_TREE_SWAPPED_DISTANCE_AND_CAST_H

struct s_havok_child_query_body;
struct s_havok_distance_query_input;

/* Moves the point by the signed separation along the normal and reverses the normal
   before passing the hit to point_collector. */
void __cdecl havok_tree_query_closest_points_swapped(
	s_havok_child_query_body const *tree_body, s_havok_child_query_body const *other_body,
	s_havok_distance_query_input const *input, long point_collector);

/* Casts in reverse and shifts hits back along the original path by the fraction travelled.
   start_collector is optional and receives initial contacts. */
void __cdecl havok_tree_query_linear_cast_swapped(
	void const *tree_body, void const *other_body, void const *input, void *collector, void *start_collector);

#endif
