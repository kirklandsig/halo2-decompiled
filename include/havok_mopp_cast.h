/* Closest-point queries and linear casts search a MOPP collision tree as the second body.
   A linear cast sweeps the moving shape's bounding box through the tree's grid. */

#ifndef HAVOK_MOPP_CAST_H
#define HAVOK_MOPP_CAST_H

struct s_havok_child_query_body;
struct s_havok_distance_query_input;

/* When the MOPP comes first, reverse the query. Move each point to the other body along the normal,
   reverse the normal and report the bodies in the caller's order. point_collector is a collector address. */
void __cdecl havok_mopp_query_closest_points_swapped(
	s_havok_child_query_body const *mopp_body, s_havok_child_query_body const *other_body,
	s_havok_distance_query_input const *input, long point_collector);

/* Express the box and its displacement in the tree body's frame. The grid walker converts them to cell units.
   The tolerance expands the shape bounds and is added again to the half extents.
   The main collector receives sweep hits and the optional start collector receives initial contacts. */
void __cdecl havok_mopp_query_linear_cast(
	void const *swept_body, void const *mopp_body, void const *input, void *collector, void *start_collector);

#endif
