/* Havok unwraps the second body to find the closest points on its tree of shapes.
   A welder is the collision agent for this wrapped tree. It discards contacts with the other body
   that neighboring shapes in the tree hide. */

#ifndef HAVOK_WRAPPER_PROXIMITY_FILTER_H
#define HAVOK_WRAPPER_PROXIMITY_FILTER_H

struct s_havok_child_query_body;
struct s_havok_distance_query_input;

/* Reports to the collector the closest points between the other body and the children of the wrapped tree.
   The other body's bounds, widened by the query tolerance in the tree's frame, select the keys of nearby
   children. For each key that passes the filter, the closest point handler for the two shapes does the test. */
void __cdecl havok_welder_query_closest_points(
	s_havok_child_query_body const *other_body, s_havok_child_query_body const *wrapped_body,
	s_havok_distance_query_input const *input, void *collector);

#endif
