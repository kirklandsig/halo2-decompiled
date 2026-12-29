/* A linear cast sweeps the first shape along a straight path past the second. Here the second shape
   wraps a child and places it by a transform. This handler swaps the bodies and calls the handler
   in physlib_transform_child_queries.h, which takes the transform shape first. */

#ifndef PHYSLIB_TRANSFORM_SWAPPED_CAST_H
#define PHYSLIB_TRANSFORM_SWAPPED_CAST_H

class c_physlib_typed_shape_view;
struct s_physlib_transform_query_side;
struct s_physlib_swapped_cast_query;

/* Reverses the cast, then restores the body order and reverses each normal.
   Both collectors shift the point along the original displacement. The multiplier is the hit fraction
   for a sweep hit and the signed separation for a contact sent to the optional start_collector. */
void __cdecl physlib_transform_query_linear_cast_swapped(
	c_physlib_typed_shape_view **other_body, s_physlib_transform_query_side const *transform_body,
	s_physlib_swapped_cast_query const *query, void *collector, void *start_collector);

#endif
