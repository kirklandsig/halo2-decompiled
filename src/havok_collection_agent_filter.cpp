// @flags /O2 /GL-
// Havok (third-party physics library): bringing the child agents of a shape collection's agent into line
// with the collision filter.
#include "havok_collection_agent.h"

// the agent of a child: release destroys it, and refresh passes the update on to it
class c_havok_refreshable_child_agent
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void slot_4() {}
	virtual void release() {}
	virtual void slot_6() {}
	virtual void refresh(s_havok_list_child_body const *child, c_havok_child_dispatch_shape **other, s_havok_list_agent_context const *context) {}
};

// adds an entry at the end, which the caller fills
static __forceinline void havok_collection_agent_append_child(s_havok_keyed_agent_array &children)
{
	if (children.size == (children.capacity_and_flags & 0x7fffffff))
	{
		havok_array_double_capacity(&children, sizeof(s_havok_keyed_child_agent));
	}
	children.size++;
}

// Asks the filter about each child of the collection. A child newly accepted gets an agent, the agent of a
// child still accepted is updated, and the agent of a child no longer accepted is released; the last entry
// then takes its place. Unlike the constructor, this adds an entry even if the dispatcher makes no agent.
// @retail 0x2ec3d0
void c_havok_collection_agent::havok_collection_agent_update_filter(s_havok_list_parent_body const *description, c_havok_child_dispatch_shape **other, s_havok_list_agent_context const *context)
{
	s_havok_list_child_body child;
	s_havok_collection_child_buffer buffer;
	child.placement = description->placement;
	child.parent = description;
	c_havok_keyed_shape_collection const *shape = (c_havok_keyed_shape_collection const *)description->shape;
	long count = shape->child_count();
	long key = shape->first_key();
	for (long n = 0; n < count; n++)
	{
		child.key = (long)shape->child(key, &buffer);
		child.index = key;
		long found = index_of_key(key);
		if (context->filter->accept(context, other, description, (c_havok_indexed_shape_list const *)shape, key).value)
		{
			if (found == -1)
			{
				havok_collection_agent_append_child(children);
				children.last_slot().key = key;
				long manager = contact_manager;
				s_havok_list_agent_dispatcher *table = context->dispatcher;
				long first = ((c_havok_child_dispatch_shape *)child.key)->type();
				long second = (*other)->type();
				s_havok_list_agent_factory handler = table->handlers[first][second];
				children.last_slot().child = handler(&child, other, context, manager);
			}
			else
			{
				((c_havok_refreshable_child_agent *)children.data[found].child)->refresh(&child, other, context);
			}
		}
		else if (found != -1)
		{
			((c_havok_refreshable_child_agent *)children.data[found].child)->release();
			children.size--;
			children.data[found] = children.data[children.size];
		}
		key = shape->next_key(key);
	}
}
