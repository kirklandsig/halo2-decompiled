/* Linear casts with the transform shape second use the same handler as casts with it first. */

#ifndef HAVOK_TRANSFORM_SWAPPED_CAST_H
#define HAVOK_TRANSFORM_SWAPPED_CAST_H

class c_havok_typed_shape_view;
struct s_havok_transform_query_side;
struct s_havok_swapped_cast_query;

/* Reverses the cast, then restores the body order and reverses each normal.
   Both collectors shift the point along the original displacement. The multiplier is the hit fraction
   for a sweep hit and the signed separation for a contact sent to the optional start_collector. */
void __cdecl havok_transform_query_linear_cast_swapped(
	c_havok_typed_shape_view **other_body, s_havok_transform_query_side const *transform_body,
	s_havok_swapped_cast_query const *query, void *collector, void *start_collector);

#endif
