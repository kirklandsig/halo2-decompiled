/* MOPP queries use the tree as the second body. */

#ifndef HAVOK_MOPP_CAST_H
#define HAVOK_MOPP_CAST_H

struct s_havok_child_query_body;
struct s_havok_distance_query_input;

/* When the MOPP comes first, reverse the query and report points in the caller's body order. */
void __cdecl havok_mopp_query_closest_points_swapped(
	s_havok_child_query_body const *mopp_body, s_havok_child_query_body const *other_body,
	s_havok_distance_query_input const *input, long point_collector);

/* Express the box and its path in the grid's local coordinates. The tolerance expands the shape bounds and
   is added again to the half extents used by the grid walker. The optional start collector receives
   contacts at the beginning of the path. */
void __cdecl havok_mopp_query_linear_cast(
	void const *swept_body, void const *mopp_body, void const *input, void *collector, void *start_collector);

#endif
