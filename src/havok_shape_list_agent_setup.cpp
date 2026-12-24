// @flags /O2 /GL- /GX
// A shape list routes collision queries to a separate agent slot for each child.
#include "havok_shape_list_agent.h"

struct s_havok_empty_agent_storage;
s_havok_empty_agent_storage *__cdecl havok_get_empty_pair_agent();

// Each accepted child gets an agent selected by the two shape types. Rejected children share
// the empty agent so that slot indices still match child indices.
// @retail 0x2edd00
c_havok_shape_list_agent::c_havok_shape_list_agent(s_havok_list_parent_body const *description, c_havok_child_dispatch_shape **other, s_havok_list_agent_context const *context, long pair_contact_manager) :
	c_havok_collection_agent_base(pair_contact_manager)
{
	s_havok_list_child_body child;
	child.parent = description;
	child.placement = description->placement;
	c_havok_indexed_shape_list const *shape = description->shape;
	children.resize(shape->child_count());
	for (long i = 0; i < children.size; i++)
	{
		child.key = shape->entries[i].key;
		child.index = i;
		if (context->filter->accept(context, other, description, shape, i).value)
		{
			s_havok_list_agent_dispatcher *table = context->dispatcher;
			long first = ((c_havok_child_dispatch_shape *)child.key)->type();
			long second = (*other)->type();
			s_havok_list_agent_factory handler = table->handlers[first][second];
			c_havok_list_child_agent **slot = &children.data[i];
			*slot = handler(&child, other, context, pair_contact_manager);
		}
		else
		{
			c_havok_list_child_agent **slot = &children.data[i];
			*slot = (c_havok_list_child_agent *)havok_get_empty_pair_agent();
		}
	}
}

#include "havok_buffered_writer.h"
class c_havok_shape_list_cleanup_view
{
public:
	void havok_shape_list_agent_cleanup();
};

void c_havok_shape_list_agent::get_penetrations(void const *a, s_havok_shape_list_side const *b, void const *input, void *collector)
{
	havok_shape_list_agent_penetrations((s_havok_shape_list_side const *)a, (long)b, (long)input, (c_havok_shape_list_stop_collector *)collector);
}

void c_havok_shape_list_agent::get_closest_points(void const *a, s_havok_shape_list_side const *b, void const *input, void *collector)
{
	havok_shape_list_agent_closest_points((s_havok_shape_list_side const *)a, (long)b, (long)input, (long)collector);
}

void c_havok_shape_list_agent::cast_pair(void const *a, s_havok_shape_list_side const *b, s_havok_shape_list_cast_query const *query, void *collector, void *start)
{
	havok_shape_list_agent_linear_cast((s_havok_shape_list_side const *)a, (long)b, (long)query, (long)collector, (long)start);
}

void c_havok_shape_list_agent::process_contacts(void const *a, s_havok_shape_list_side const *b, void const *input, s_havok_shape_list_contact_array **hits)
{
	havok_shape_list_agent_collect_contacts((s_havok_shape_list_side const *)a, (long)b, (long)input, (long)hits);
}

void c_havok_shape_list_agent::cleanup()
{
	((c_havok_shape_list_cleanup_view *)this)->havok_shape_list_agent_cleanup();
}

// The shared query implementation returns false for the agent that takes the list first.
void c_havok_shape_list_agent::is_symmetric(bool *result)
{
	((c_havok_stream_writer *)this)->c_havok_stream_writer::query(result);
}

void c_havok_shape_list_agent::update_filter(s_havok_shape_list_other_shape **a, s_havok_shape_list_side const *b, s_havok_shape_list_query_input const *context)
{
	havok_shape_list_agent_update_filter((s_havok_shape_list_side const *)a, (s_havok_shape_list_other_shape **)b, context);
}
