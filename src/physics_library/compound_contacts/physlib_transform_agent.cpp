// @flags /O2 /GL- /GX
// The factory creates a collision agent for pairs with the transform shape first.
// The agent forwards collision queries to the wrapped child.
#include "physlib_transform_agent.h"
#include "physlib_agent_queries.h"

// Returns a new agent that pairs the transformed child with the opposing body.
// @retail 0x2ed170
c_physlib_transform_agent *__cdecl physlib_transform_agent_create(
	s_physlib_transform_agent_side const *transform_body, c_physlib_shape_type_view **other_body,
	s_physlib_transform_factory_table **collision_input, long contact_manager)
{
	return new c_physlib_transform_agent(transform_body, other_body, collision_input, contact_manager);
}

// is_swapped uses the writer's implementation of a query that always answers false.
#include "physlib_buffered_writer.h"

// physlib_transform_child_queries.cpp implements each query as a method of a view class. The views have
// child_agent at the same offset as this agent, so the casts below only select the view.
// Some views take body and collector addresses as words.

// Reports overlaps with the transformed child.
void c_physlib_transform_agent::get_penetrations(void const *transform_body, void const *other_body, void const *input, void *collector)
{
	((c_physlib_transform_overlap_view *)this)->physlib_transform_agent_penetrations(transform_body, other_body, input, collector);
}

// Reports the closest points on the child and the opposing shape.
void c_physlib_transform_agent::get_closest_points(void const *transform_body, void const *other_body, void const *input, void *collector)
{
	((c_physlib_transform_distance_view *)this)->physlib_transform_agent_closest_points(transform_body, other_body, input, collector);
}

// Sweeps the child and optionally reports contacts at the start of the path.
void c_physlib_transform_agent::cast_pair(void const *transform_body, void const *other_body, void const *input, void *collector, void *start_collector)
{
	((c_physlib_transform_agent_view *)this)->physlib_transform_agent_linear_cast(
		(s_physlib_transform_query_side const *)transform_body, (long)other_body, (long)input, (long)collector, (long)start_collector);
}

// Updates contacts between the transformed child and the opposing body.
void c_physlib_transform_agent::process_contacts(void const *transform_body, void const *other_body, void const *input, void *hits)
{
	((c_physlib_transform_agent_view *)this)->physlib_transform_agent_collect_contacts(
		(s_physlib_transform_query_side const *)transform_body, (long)other_body, (long)input, (long)hits);
}

// Releases the child agent and destroys this agent.
void c_physlib_transform_agent::cleanup()
{
	((c_physlib_single_child_owner *)this)->physlib_transform_agent_cleanup();
}

// Writes false because this agent keeps the original body order.
// It uses the stream writer's implementation of a query that always answers false.
void c_physlib_transform_agent::is_swapped(bool *result)
{
	((c_physlib_stream_writer *)this)->c_physlib_stream_writer::seek_supported(result);
}

// Passes the new collision filter to the child agent.
void c_physlib_transform_agent::update_filter(void const *transform_body, void const *other_body, void *input)
{
	((c_physlib_transform_filter_view *)this)->physlib_transform_agent_update_filter(transform_body, other_body, input);
}
