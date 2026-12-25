/* The contact welder handles distance and sweep queries with the wrapped tree first. */

#ifndef HAVOK_WELDER_REVERSE_QUERIES_H
#define HAVOK_WELDER_REVERSE_QUERIES_H

struct s_havok_child_query_body;
struct s_havok_distance_query_input;

/* The value argument points to the caller's collector. Each hit moves along its normal to the opposite
   body, and the normal reverses. The tree search uses the caller's updated distance limit for
   subsequent hits. */
void __cdecl havok_welder_reverse_closest_points(
	s_havok_child_query_body const *a, s_havok_child_query_body const *b,
	s_havok_distance_query_input const *input, long value);

/* Swapping the bodies reverses the cast direction. Both collectors use the original direction to put hits
   back in the caller's frame. The optional second collector gets contacts at the start. */
void __cdecl havok_welder_reverse_linear_cast(
	void const *a, void const *b, void const *input, void *collector, void *second_collector);

#endif
