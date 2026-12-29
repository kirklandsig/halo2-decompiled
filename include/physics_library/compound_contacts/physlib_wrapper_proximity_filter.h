/* The welder's closest point query. It looks inside a wrapper, a shape that holds one other shape, for the points
   of a tree of shapes that are closest to the other body. An agent is the object that finds the contacts of a pair
   of shapes. A welder is the agent for such a wrapped tree. It discards contacts that neighboring shapes hide.
   The welder's update for a new collision filter, in the same source file, is declared in physlib_bounded_pair_agent.h. */

#ifndef PHYSLIB_WRAPPER_PROXIMITY_FILTER_H
#define PHYSLIB_WRAPPER_PROXIMITY_FILTER_H

struct s_physlib_child_query_body;
struct s_physlib_distance_query_input;

/* Reports to the collector the closest points between the other body and the children of the wrapped tree.
   The other body's bounds, widened by the query tolerance in the tree's frame, select the keys of nearby
   children. For each key that passes the filter, the closest point handler for the two shapes does the test.
   The shape of wrapper_body is the wrapper. */
void __cdecl physlib_welder_query_closest_points(
	s_physlib_child_query_body const *other_body, s_physlib_child_query_body const *wrapper_body,
	s_physlib_distance_query_input const *input, void *collector);

#endif
