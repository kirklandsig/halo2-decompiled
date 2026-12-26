// @flags /O2 /GL-
// Havok (third-party physics library): bringing the child agents of a shape collection's agent into line
// with the collision filter.
#include "havok_collection_agent.h"

// A child that still passes the filter receives the update through refresh.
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

static __forceinline void havok_collection_agent_append_child(s_havok_keyed_agent_array &children)
{
	if (children.size == (children.capacity_and_flags & k_havok_array_capacity_mask))
	{
		havok_array_double_capacity(&children, sizeof(s_havok_keyed_child_agent));
	}
	children.size++;
}

// For each accepted key, refresh the existing agent or append an entry even if the factory returns null.
// The constructor skips null results. Later queries and cleanup assume every entry has an agent.
// For a rejected key, release any stored agent and move the last entry into its slot.
// @retail 0x2ec3d0
void c_havok_collection_agent::havok_collection_agent_update_filter(s_havok_list_parent_body const *collection_body, c_havok_child_dispatch_shape **other, s_havok_list_agent_context const *context)
{
	s_havok_list_child_body child;
	s_havok_collection_child_buffer buffer;
	child.placement = collection_body->placement;
	child.parent = collection_body;
	c_havok_keyed_shape_collection const *shape = (c_havok_keyed_shape_collection const *)collection_body->shape;
	long count = shape->child_count();
	long key = shape->first_key();
	for (long child_index = 0; child_index < count; child_index++)
	{
		child.shape = (long)shape->child(key, &buffer);
		child.key = key;
		long existing_index = index_of_key(key);
		if (context->filter->accept(context, other, collection_body, (c_havok_indexed_shape_list const *)shape, key).value)
		{
			if (existing_index == NONE)
			{
				havok_collection_agent_append_child(children);
				children.last_slot().key = key;
				long shared_contact_manager = contact_manager;
				s_havok_list_agent_dispatcher *table = context->dispatcher;
				long child_shape_type = ((c_havok_child_dispatch_shape *)child.shape)->type();
				long other_shape_type = (*other)->type();
				s_havok_list_agent_factory handler = table->handlers[child_shape_type][other_shape_type];
				children.last_slot().child = handler(&child, other, context, shared_contact_manager);
			}
			else
			{
				((c_havok_refreshable_child_agent *)children.data[existing_index].child)->refresh(&child, other, context);
			}
		}
		else if (existing_index != NONE)
		{
			((c_havok_refreshable_child_agent *)children.data[existing_index].child)->release();
			children.size--;
			children.data[existing_index] = children.data[children.size];
		}
		key = shape->next_key(key);
	}
}
