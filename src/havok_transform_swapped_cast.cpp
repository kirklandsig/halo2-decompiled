// @flags /O2 /GL- /GX
// Linear casts with the transform shape second use the same handler as casts with it first.

#include "havok_reversed_cast.h"

struct s_havok_transform_query_side;
class c_havok_typed_shape_view;
struct s_havok_transform_cast_table;

void __cdecl havok_transform_query_linear_cast(s_havok_transform_query_side const *description, c_havok_typed_shape_view **other, s_havok_transform_cast_table **dispatcher, long collector, long second_collector);

// Swapping shapes reverses the cast direction. Each collector shifts hits along the original
// direction, reverses the normal and restores the caller's shape order. The second collector is optional.
// @retail 0x2ed2a0
void __cdecl havok_transform_query_linear_cast_swapped(c_havok_typed_shape_view **other, s_havok_transform_query_side const *description, s_havok_swapped_cast_query const *query, void *collector, void *second_collector)
{
	s_havok_swapped_cast_query swapped;
	havok_pair_reverse_cast_query(&swapped, query);
	c_havok_reversed_cast_collector first(query->direction, collector);
	if (second_collector)
	{
		c_havok_reversed_cast_collector second(query->direction, second_collector);
		havok_transform_query_linear_cast(description, other, (s_havok_transform_cast_table **)&swapped, (long)&first, (long)&second);
	}
	else
	{
		havok_transform_query_linear_cast(description, other, (s_havok_transform_cast_table **)&swapped, (long)&first, 0);
	}
}
