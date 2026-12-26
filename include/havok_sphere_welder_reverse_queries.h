/* The sphere welder handles closest point queries and linear casts with the collection first by querying
   its child tree with the sphere first. */

#ifndef HAVOK_SPHERE_WELDER_REVERSE_QUERIES_H
#define HAVOK_SPHERE_WELDER_REVERSE_QUERIES_H

struct s_havok_child_query_body;
struct s_havok_distance_query_input;

/* Finds the closest points between the sphere and the wrapped collection's child tree.
   Each point moves to the sphere and its normal reverses. The signed gap stays the same.
   output_collector holds the address of the caller's point collector. */
void __cdecl havok_sphere_welder_reverse_proximity(
	s_havok_child_query_body const *wrapped_body, s_havok_child_query_body const *sphere_body,
	s_havok_distance_query_input const *input, long output_collector);

/* Cast in the opposite direction and return hits in the original frame. The optional second collector
   receives contacts at the start of the cast. */
void __cdecl havok_sphere_welder_reverse_cast(
	void const *wrapped_body, void const *sphere_body, void const *input, void *collector, void *start_collector);

#endif
