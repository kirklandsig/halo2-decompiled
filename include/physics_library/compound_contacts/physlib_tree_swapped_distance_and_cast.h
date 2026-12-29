/* When the tree comes first, these queries exchange the bodies so the search can test the other shape
   against the tree's children. */

#ifndef PHYSLIB_TREE_SWAPPED_DISTANCE_AND_CAST_H
#define PHYSLIB_TREE_SWAPPED_DISTANCE_AND_CAST_H

struct s_physlib_child_query_body;
struct s_physlib_distance_query_input;

/* Reports closest points between the tree's children and the other body, with the tree child first.
   point_collector holds the address of the caller's point collector. Each hit moves along the normal
   by the signed separation and gets the opposite normal. The query takes the collector's updated limit. */
void __cdecl physlib_tree_query_closest_points_swapped(
	s_physlib_child_query_body const *tree_body, s_physlib_child_query_body const *other_body,
	s_physlib_distance_query_input const *input, long point_collector);

/* Sweeps the tree against the other body by moving that body through the tree against the direction
   in input, an s_physlib_swapped_cast_query (physlib_reversed_cast.h). The wrappers reverse the normal
   and shift each point by the original displacement times the fourth component of its position.
   This component holds the hit fraction for a sweep hit and the signed separation for a contact
   sent to the optional start_collector. */
void __cdecl physlib_tree_query_linear_cast_swapped(
	void const *tree_body, void const *other_body, void const *input, void *collector, void *start_collector);

#endif
