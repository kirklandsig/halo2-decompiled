// @flags /O2 /GL- /GX
// The constructor sets up one agent slot per child of a shape list.
// The virtual methods below it take the list first for collision queries and filter updates.
// Cleanup releases the child agents before destroying the list agent.

#include "havok_shape_list_agent.h"
#include "havok_empty_agent_singleton.h"

// Sets up one collision agent slot for each child in the list.
// Each accepted child gets an agent selected by the two shape types.
// Rejected children share the empty agent so that slot indices still match child indices.
// @retail 0x2edd00
c_havok_shape_list_agent::c_havok_shape_list_agent(
	s_havok_list_parent_body const *description, c_havok_child_dispatch_shape **other,
	s_havok_list_agent_context const *context, long pair_contact_manager) :
	c_havok_collection_agent_base(pair_contact_manager)
{
	s_havok_list_child_body child;
	child.parent = description;
	child.placement = description->placement;
	c_havok_indexed_shape_list const *shape = description->shape;
	children.resize(shape->child_count());
	for (long i = 0; i < children.size; i++)
	{
		child.shape = shape->entries[i].shape;
		child.key = i;
		if (context->filter->accept(context, other, description, shape, i).value)
		{
			s_havok_list_agent_dispatcher *table = context->dispatcher;
			// The child body stores its shape pointer as a word.
			long child_type = ((c_havok_child_dispatch_shape *)child.shape)->type();
			long other_type = (*other)->type();
			s_havok_list_agent_factory handler = table->handlers[child_type][other_type];
			c_havok_list_child_agent **slot = &children.data[i];
			*slot = handler(&child, other, context, pair_contact_manager);
		}
		else
		{
			c_havok_list_child_agent **slot = &children.data[i];
			// The singleton's storage holds an agent with the same query slots.
			*slot = (c_havok_list_child_agent *)havok_get_empty_pair_agent();
		}
	}
}

#include "havok_buffered_writer.h"

// Forward collision queries with the list as the first body.
// The virtual methods share signatures with the agent that takes the list second.
// The list-first implementations take the list body explicitly and receive the
// other body's address and the query input address as words.
void c_havok_shape_list_agent::get_penetrations(void const *description, s_havok_shape_list_side const *other, void const *input, void *collector)
{
	havok_shape_list_agent_penetrations((s_havok_shape_list_side const *)description, (long)other, (long)input,
		(c_havok_shape_list_stop_collector *)collector);
}

void c_havok_shape_list_agent::get_closest_points(void const *description, s_havok_shape_list_side const *other, void const *input, void *collector)
{
	havok_shape_list_agent_closest_points((s_havok_shape_list_side const *)description, (long)other, (long)input, (long)collector);
}

void c_havok_shape_list_agent::cast_pair(void const *description, s_havok_shape_list_side const *other, s_havok_shape_list_cast_query const *query, void *collector, void *start_collector)
{
	havok_shape_list_agent_linear_cast((s_havok_shape_list_side const *)description, (long)other, (long)query, (long)collector, (long)start_collector);
}

void c_havok_shape_list_agent::process_contacts(void const *description, s_havok_shape_list_side const *other, void const *input, s_havok_shape_list_contact_array **hits)
{
	havok_shape_list_agent_collect_contacts((s_havok_shape_list_side const *)description, (long)other, (long)input, (long)hits);
}

void c_havok_shape_list_agent::cleanup()
{
	((c_havok_shape_list_cleanup_view *)this)->havok_shape_list_agent_cleanup();
}

// Writes false to result because this agent takes the list first.
// The stream writer uses the same function to report that it cannot seek.
void c_havok_shape_list_agent::is_swapped(bool *result)
{
	((c_havok_stream_writer *)this)->c_havok_stream_writer::seek_supported(result);
}

// Updates the child agents to reflect the current collision filter.
// The virtual signature uses the swapped agent's argument types.
// Here description is the list body and other is its partner.
void c_havok_shape_list_agent::update_filter(s_havok_shape_list_other_shape **description,
	s_havok_shape_list_side const *other, s_havok_shape_list_query_input const *context)
{
	havok_shape_list_agent_update_filter((s_havok_shape_list_side const *)description, (s_havok_shape_list_other_shape **)other, context);
}
