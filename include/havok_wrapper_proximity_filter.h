/* Havok unwraps the second body to find the closest points on its tree of shapes. */

#ifndef HAVOK_WRAPPER_PROXIMITY_FILTER_H
#define HAVOK_WRAPPER_PROXIMITY_FILTER_H

struct s_havok_child_query_body;
struct s_havok_distance_query_input;

/* Search within the query tolerance and send closest points for accepted children to the collector. */
void __cdecl havok_welder_query_closest_points(
	s_havok_child_query_body const *other_body, s_havok_child_query_body const *wrapped_body,
	s_havok_distance_query_input const *input, void *collector);

#endif
