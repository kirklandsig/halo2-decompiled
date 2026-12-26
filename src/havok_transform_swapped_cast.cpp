// @flags /O2 /GL- /GX
// When the transform shape comes second, this handler reverses the cast and delegates
// to the handler for a transform shape in first position.

#include "havok_reversed_cast.h"
#include "havok_transform_swapped_cast.h"
#include "havok_transform_child_queries.h"

struct s_havok_transform_query_side;
class c_havok_typed_shape_view;
struct s_havok_transform_cast_table;

// Casts with the transformed child first and reports hits in the caller's shape order.
// Swapping the shapes reverses the cast direction. Each collector shifts hits along the original
// direction and reverses the normal. The second collector is optional.
// Neither collector inherits the caller's initial limit.
// @retail 0x2ed2a0
void __cdecl havok_transform_query_linear_cast_swapped(c_havok_typed_shape_view **other_body, s_havok_transform_query_side const *wrapped_body, s_havok_swapped_cast_query const *query, void *collector, void *start_collector)
{
	s_havok_swapped_cast_query swapped;
	havok_pair_reverse_cast_query(&swapped, query);
	c_havok_reversed_cast_collector first(query->direction, collector);
	if (start_collector)
	{
		c_havok_reversed_cast_collector second(query->direction, start_collector);
		havok_transform_query_linear_cast(wrapped_body, other_body, (s_havok_transform_cast_table **)&swapped,
			(long)&first, (long)&second);
	}
	else
	{
		havok_transform_query_linear_cast(wrapped_body, other_body, (s_havok_transform_cast_table **)&swapped, (long)&first, 0);
	}
}
