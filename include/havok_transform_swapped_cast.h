/* Linear casts with the transform shape second use the same handler as casts with it first. */

#ifndef HAVOK_TRANSFORM_SWAPPED_CAST_H
#define HAVOK_TRANSFORM_SWAPPED_CAST_H

class c_havok_typed_shape_view;
struct s_havok_transform_query_side;
struct s_havok_swapped_cast_query;

/* Swapping shapes reverses the cast direction. Each collector shifts hits along the original direction,
   reverses the normal and restores the caller's shape order.
   The optional start collector receives initial contacts. */
void __cdecl havok_transform_query_linear_cast_swapped(
	c_havok_typed_shape_view **other_body, s_havok_transform_query_side const *wrapped_body,
	s_havok_swapped_cast_query const *query, void *collector, void *start_collector);

#endif
