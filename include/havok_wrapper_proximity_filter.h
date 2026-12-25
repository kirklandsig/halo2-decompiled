/* Havok unwraps the second body to find the closest points on its tree of shapes. */

#ifndef HAVOK_WRAPPER_PROXIMITY_FILTER_H
#define HAVOK_WRAPPER_PROXIMITY_FILTER_H

struct s_havok_child_query_body;
struct s_havok_distance_query_input;

void __cdecl havok_welder_query_closest_points(
	s_havok_child_query_body const *a, s_havok_child_query_body const *b,
	s_havok_distance_query_input const *input, void *collector);

#endif
