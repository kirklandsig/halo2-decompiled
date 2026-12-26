/* The contact welder handles distance and sweep queries with the wrapped tree first. */

#ifndef HAVOK_WELDER_REVERSE_QUERIES_H
#define HAVOK_WELDER_REVERSE_QUERIES_H

struct s_havok_child_query_body;
struct s_havok_distance_query_input;

/* The point collector address travels in a long. Move each hit to the opposite body and reverse the
   normal. After each hit the collector copies back the caller's distance limit. The tree still
   visits every candidate key that passes the filter. */
void __cdecl havok_welder_reverse_closest_points(
	s_havok_child_query_body const *wrapped_body, s_havok_child_query_body const *other_body,
	s_havok_distance_query_input const *input, long point_collector);

/* Swapping the bodies reverses the cast direction. Both collectors use the original direction to put hits
   back in the caller's frame. The optional second collector gets contacts at the start. */
void __cdecl havok_welder_reverse_linear_cast(
	void const *wrapped_body, void const *other_body, void const *input, void *collector, void *start_collector);

#endif
