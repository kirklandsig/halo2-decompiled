// @flags /O2 /GL- /GX
// Havok (third-party physics library): a query for a pair of shapes passed on
// to the collector's own handler for the pair the other way round.
#include "havok_reversed_cast.h"

struct s_havok_transform_query_side;
class c_havok_typed_shape_view;

class c_havok_transform_agent_view
{
public:
	void havok_transform_agent_linear_cast(s_havok_transform_query_side const *description, long arg_1, long arg_2, long arg_3, long arg_4);
};

class c_havok_transform_agent_swapped_view : public c_havok_transform_agent_view
{
public:
	void havok_transform_agent_linear_cast_swapped(c_havok_typed_shape_view **other, s_havok_transform_query_side const *description, s_havok_swapped_cast_query const *query, void *collector, void *second_collector);
};

// Casts through the agent of a transform shape given second, reversing the path and turning hits back.
// @retail 0x2ed4e0
void c_havok_transform_agent_swapped_view::havok_transform_agent_linear_cast_swapped(c_havok_typed_shape_view **other, s_havok_transform_query_side const *description, s_havok_swapped_cast_query const *query, void *collector, void *second_collector)
{
	s_havok_swapped_cast_query swapped;
	havok_pair_reverse_cast_query(&swapped, query);
	c_havok_reversed_cast_collector first(query->direction, collector);
	if (second_collector)
	{
		c_havok_reversed_cast_collector second(query->direction, second_collector);
		havok_transform_agent_linear_cast(description, (long)other, (long)&swapped, (long)&first, (long)&second);
	}
	else
	{
		havok_transform_agent_linear_cast(description, (long)other, (long)&swapped, (long)&first, 0);
	}
}
