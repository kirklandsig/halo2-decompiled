/* Havok unwraps the second body to find the closest points on its tree of shapes. */

#ifndef HAVOK_WRAPPER_PROXIMITY_FILTER_H
#define HAVOK_WRAPPER_PROXIMITY_FILTER_H

struct s_havok_child_query_body;
struct s_havok_distance_query_input;

/* Expand the other body's bounds by the query tolerance in the tree's frame. For each overlapping
   key that passes the filter, ask the child shape's closest point handler to report to the collector. */
void __cdecl havok_welder_query_closest_points(
	s_havok_child_query_body const *other_body, s_havok_child_query_body const *wrapped_body,
	s_havok_distance_query_input const *input, void *collector);

#endif
