// @flags /O2 /GL- /GX
// When the transform shape comes second, Havok reverses the cast direction to query the child first.
// Both collectors shift the point along the original displacement. The sweep collector scales it
// by the hit fraction and the optional start collector by the signed separation.
// Neither collector inherits the caller's initial limit.
#include "havok_reversed_cast.h"

struct s_havok_transform_query_side;
class c_havok_typed_shape_view;

class c_havok_transform_agent_view
{
public:
	void havok_transform_agent_linear_cast(s_havok_transform_query_side const *description, long b, long input, long cast_collector, long start);
};

class c_havok_transform_agent_swapped_view : public c_havok_transform_agent_view
{
public:
	void havok_transform_agent_linear_cast_swapped(c_havok_typed_shape_view **other, s_havok_transform_query_side const *description, s_havok_swapped_cast_query const *query, void *collector, void *start_collector);
};

// @retail 0x2ed4e0
void c_havok_transform_agent_swapped_view::havok_transform_agent_linear_cast_swapped(c_havok_typed_shape_view **other, s_havok_transform_query_side const *description, s_havok_swapped_cast_query const *query, void *collector, void *start_collector)
{
	s_havok_swapped_cast_query swapped;
	havok_pair_reverse_cast_query(&swapped, query);
	c_havok_reversed_cast_collector first(query->direction, collector);
	if (start_collector)
	{
		c_havok_reversed_cast_collector second(query->direction, start_collector);
		havok_transform_agent_linear_cast(description, (long)other, (long)&swapped, (long)&first, (long)&second);
	}
	else
	{
		havok_transform_agent_linear_cast(description, (long)other, (long)&swapped, (long)&first, 0);
	}
}
