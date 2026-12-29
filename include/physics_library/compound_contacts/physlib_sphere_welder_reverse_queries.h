/* Closest point queries and linear casts when a wrapped shape collection comes before a sphere.
   The sphere welder is the collision agent for this pair that filters redundant contacts between
   neighboring shapes. Both queries work without that agent. They test the collection's child tree with
   the sphere first. */

#ifndef PHYSLIB_SPHERE_WELDER_REVERSE_QUERIES_H
#define PHYSLIB_SPHERE_WELDER_REVERSE_QUERIES_H

struct s_physlib_child_query_body;
struct s_physlib_distance_query_input;

/* Finds the closest points between the sphere and the wrapped collection's child tree.
   Each reported point lies on the sphere. Its normal points from the sphere toward the collection.
   The signed gap stays the same.
   output_collector holds the address of the caller's point collector. */
void __cdecl physlib_sphere_welder_reverse_proximity(
	s_physlib_child_query_body const *wrapped_body, s_physlib_child_query_body const *sphere_body,
	s_physlib_distance_query_input const *input, long output_collector);

/* Casts the sphere against the wrapped collection's child tree in the opposite direction and reports
   hits in the original frame. The optional second collector receives contacts at the start of the cast. */
void __cdecl physlib_sphere_welder_reverse_cast(
	void const *wrapped_body, void const *sphere_body, void const *input, void *collector, void *start_collector);

#endif
