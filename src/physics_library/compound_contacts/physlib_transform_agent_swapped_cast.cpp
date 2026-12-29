// @flags /O2 /GL- /GX
// A linear cast tests one shape along a straight path past another.
// When the transform shape comes second, the physics library uses the stored child agent for the cast.
// physlib_transform_swapped_cast.cpp does the same without a stored agent.
// The physics library reverses the cast direction to query the child first.
// Both collectors shift the point along the original displacement. The sweep collector scales it
// by the hit fraction and the optional start collector by the signed separation.
// Neither collector inherits the caller's initial limit.
#include "physlib_reversed_cast.h"
#include "physlib_agent_queries.h"

// Casts the child along the reversed path and returns hits to the collectors in the original body order.
// @retail 0x2ed4e0
void c_physlib_transform_agent_swapped_view::physlib_transform_agent_linear_cast_swapped(
	c_physlib_typed_shape_view **other, s_physlib_transform_query_side const *transform_body,
	s_physlib_swapped_cast_query const *query, void *collector, void *start_collector)
{
	s_physlib_swapped_cast_query swapped;
	physlib_pair_reverse_cast_query(&swapped, query);
	c_physlib_flip_cast_collector sweep_collector(query->displacement, collector);
	// The child query takes the other body, query and collector addresses as words.
	if (start_collector)
	{
		c_physlib_flip_cast_collector initial_contact_collector(query->displacement, start_collector);
		physlib_transform_agent_linear_cast(transform_body, (long)other, (long)&swapped,
			(long)&sweep_collector, (long)&initial_contact_collector);
	}
	else
	{
		physlib_transform_agent_linear_cast(transform_body, (long)other, (long)&swapped, (long)&sweep_collector, 0);
	}
}
