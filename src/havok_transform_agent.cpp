// @flags /O2 /GL- /GX
// The factory creates a collision agent for pairs with the transform shape first.
// The agent forwards collision queries to the wrapped child.
#include "havok_transform_agent.h"
#include "havok_agent_queries.h"

// Returns a new agent that pairs the transformed child with the opposing body.
// @retail 0x2ed170
c_havok_transform_agent *__cdecl havok_transform_agent_create(
	s_havok_transform_agent_side const *description, c_havok_transform_type_view **other,
	s_havok_transform_factory_table **collision_input, long pair_manager)
{
	return new c_havok_transform_agent(description, other, collision_input, pair_manager);
}

// is_swapped uses the writer's implementation of a query that always answers false.
#include "havok_buffered_writer.h"

// The query views share the child agent slot. Some pass body and collector addresses as words.

// Reports overlaps with the transformed child.
void c_havok_transform_agent::get_penetrations(void const *wrapped_body, void const *other_body, void const *input, void *collector)
{
	((c_havok_transform_overlap_view *)this)->havok_transform_agent_penetrations(wrapped_body, other_body, input, collector);
}

// Reports the closest points on the child and the opposing shape.
void c_havok_transform_agent::get_closest_points(void const *wrapped_body, void const *other_body, void const *input, void *collector)
{
	((c_havok_transform_distance_view *)this)->havok_transform_agent_closest_points(wrapped_body, other_body, input, collector);
}

// Sweeps the child and optionally reports contacts at the start of the path.
void c_havok_transform_agent::cast_pair(void const *wrapped_body, void const *other_body, void const *input, void *collector, void *start_collector)
{
	((c_havok_transform_agent_view *)this)->havok_transform_agent_linear_cast(
		(s_havok_transform_query_side const *)wrapped_body, (long)other_body, (long)input, (long)collector, (long)start_collector);
}

// Updates contacts between the transformed child and the opposing body.
void c_havok_transform_agent::process_contacts(void const *wrapped_body, void const *other_body, void const *input, void *hits)
{
	((c_havok_transform_agent_view *)this)->havok_transform_agent_collect_contacts(
		(s_havok_transform_query_side const *)wrapped_body, (long)other_body, (long)input, (long)hits);
}

// Releases the child agent and destroys this agent.
void c_havok_transform_agent::cleanup()
{
	((c_havok_single_child_owner *)this)->havok_transform_agent_cleanup();
}

// Writes false because this agent keeps the original body order.
// It uses the stream writer's implementation of a query that always answers false.
void c_havok_transform_agent::is_swapped(bool *result)
{
	((c_havok_stream_writer *)this)->c_havok_stream_writer::seek_supported(result);
}

// Passes the new collision filter to the child agent.
void c_havok_transform_agent::update_filter(void const *wrapped_body, void const *other_body, void *input)
{
	((c_havok_transform_filter_view *)this)->havok_transform_agent_update_filter(wrapped_body, other_body, input);
}
