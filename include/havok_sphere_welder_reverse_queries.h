/* The sphere welder handles closest point queries and linear casts with the collection first by querying
   its child tree with the sphere first. */

#ifndef HAVOK_SPHERE_WELDER_REVERSE_QUERIES_H
#define HAVOK_SPHERE_WELDER_REVERSE_QUERIES_H

struct s_havok_child_query_body;
struct s_havok_distance_query_input;

/* The value argument points to the caller's collector. The wrapper swaps the bodies, moves each contact
   point along the normal to the other body and reverses the normal before forwarding the hit. */
void __cdecl havok_sphere_welder_reverse_proximity(
	s_havok_child_query_body const *a, s_havok_child_query_body const *b,
	s_havok_distance_query_input const *input, long value);

/* The cast runs in the opposite direction. Both collectors use the original direction to report hits in
   the caller's frame. */
void __cdecl havok_sphere_welder_reverse_cast(
	void const *a, void const *b, void const *input, void *collector, void *second_collector);

#endif
