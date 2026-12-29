/* Distance and sweep queries for the contact welder when the wrapped tree comes first.
   A contact welder filters out contacts hidden by neighboring parts of a wrapped tree. */

#ifndef PHYSLIB_WELDER_REVERSE_QUERIES_H
#define PHYSLIB_WELDER_REVERSE_QUERIES_H

struct s_physlib_child_query_body;
struct s_physlib_distance_query_input;

/* Finds closest points between the wrapped tree's children and the other body.
   The caller passes the point collector's address in a long. The flip collector moves each hit
   to the opposite body and reverses the normal. After each hit it copies back the caller's
   distance limit. The tree still visits every candidate key that passes the filter. */
void __cdecl physlib_welder_reverse_closest_points(
	s_physlib_child_query_body const *wrapped_body, s_physlib_child_query_body const *other_body,
	s_physlib_distance_query_input const *input, long point_collector);

/* Tests a sweep of the wrapped tree against the other body.
   The tree query casts the other body in the opposite direction. Both collectors use the
   original direction to put hits back in the caller's frame. The optional second collector
   gets contacts at the start. Both bodies are s_physlib_child_query_body records
   (physlib_wrapped_shape_queries.h). input points to an s_physlib_swapped_cast_query (physlib_reversed_cast.h). */
void __cdecl physlib_welder_reverse_linear_cast(
	void const *wrapped_body, void const *other_body, void const *input, void *collector, void *start_collector);

#endif
