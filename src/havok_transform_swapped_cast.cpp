// @flags /O2 /GL- /GX
// This file casts without a stored agent when the transform shape comes second.
// The handler reverses the cast and delegates to the handler for a transform shape in first position.
// havok_transform_agent_swapped_cast.cpp does the same with the stored child agent.

#include "havok_reversed_cast.h"
#include "havok_transform_swapped_cast.h"
#include "havok_transform_child_queries.h"

struct s_havok_transform_query_side;
class c_havok_typed_shape_view;
struct s_havok_transform_cast_table;

// Casts with the transformed child first and reports hits in the caller's shape order.
// Swapping the shapes reverses the cast direction. Each collector shifts hits along the original
// direction and reverses the normal. The fourth component of a hit gives the path fraction
// for the sweep and the signed separation for the optional initial contact collector.
// Neither collector inherits the caller's initial limit.
// other_body points to the full body record, whose first field is the shape pointer.
// @retail 0x2ed2a0
void __cdecl havok_transform_query_linear_cast_swapped(c_havok_typed_shape_view **other_body, s_havok_transform_query_side const *transform_body, s_havok_swapped_cast_query const *query, void *collector, void *start_collector)
{
	// The child query reads the dispatcher from the first word and takes collector addresses as longs.
	s_havok_swapped_cast_query swapped;
	havok_pair_reverse_cast_query(&swapped, query);
	c_havok_flip_cast_collector sweep_collector(query->displacement, collector);
	if (start_collector)
	{
		c_havok_flip_cast_collector initial_contact_collector(query->displacement, start_collector);
		havok_transform_query_linear_cast(transform_body, other_body, (s_havok_transform_cast_table **)&swapped,
			(long)&sweep_collector, (long)&initial_contact_collector);
	}
	else
	{
		havok_transform_query_linear_cast(transform_body, other_body, (s_havok_transform_cast_table **)&swapped, (long)&sweep_collector, 0);
	}
}
