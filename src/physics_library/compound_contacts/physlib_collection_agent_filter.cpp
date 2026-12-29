// @flags /O2 /GL-
// Bringing the child agents of a shape collection's agent into line with the collision filter.
#include "physlib_collection_agent.h"

// Only release and refresh are called here. They occupy the cleanup and update_filter
// slots of c_shape_pair_queries. A child that still passes the filter receives the update through refresh.
class c_physlib_refreshable_child_agent
{
public:
	virtual void unused_destructor_slot() {}
	virtual void unused_get_penetrations_slot() {}
	virtual void unused_get_closest_points_slot() {}
	virtual void unused_cast_pair_slot() {}
	virtual void unused_process_contacts_slot() {}
	virtual void release() {}
	virtual void unused_is_swapped_slot() {}
	virtual void refresh(s_physlib_list_child_body const *child, c_physlib_child_dispatch_shape **other, s_physlib_list_agent_context const *context) {}
};

// Reserves a slot for a newly accepted key before the dispatcher creates its agent.
static __forceinline void physlib_collection_agent_append_child(s_physlib_keyed_agent_array &children)
{
	if (children.size == (children.capacity_and_flags & k_physlib_array_capacity_mask))
	{
		physlib_array_double_capacity(&children, sizeof(s_physlib_keyed_child_agent));
	}
	children.size++;
}

// Updates the collection's child agents to match the collision filter.
// For an accepted key, it refreshes the existing agent or appends an entry even if the factory returns null.
// The constructor skips null results. Later queries and cleanup assume every entry has an agent.
// For a rejected key, it releases any stored agent and moves the last entry into its slot.
// @retail 0x2ec3d0
void c_physlib_collection_agent::physlib_collection_agent_update_filter(s_physlib_list_parent_body const *collection_body, c_physlib_child_dispatch_shape **other, s_physlib_list_agent_context const *context)
{
	s_physlib_list_child_body child;
	s_physlib_collection_child_buffer buffer;
	child.placement = collection_body->placement;
	child.parent = collection_body;
	// The body record is shared with the shape list agent, so it types its shape as a shape list.
	// The shape here is a collection, which gives its children by key and not by index.
	c_physlib_keyed_shape_collection const *shape = (c_physlib_keyed_shape_collection const *)collection_body->shape;
	long count = shape->child_count();
	long key = shape->first_key();
	for (long child_index = 0; child_index < count; child_index++)
	{
		child.shape = (long)shape->child(key, &buffer);
		child.key = key;
		long existing_index = index_of_key(key);
		if (context->filter->accept(context, other, collection_body, (c_physlib_indexed_shape_list const *)shape, key).value)
		{
			if (existing_index == NONE)
			{
				physlib_collection_agent_append_child(children);
				children.last_slot().key = key;
				long shared_contact_manager = contact_manager;
				s_physlib_list_agent_dispatcher *table = context->dispatcher;
				long child_shape_type = ((c_physlib_child_dispatch_shape *)child.shape)->type();
				long other_shape_type = (*other)->type();
				s_physlib_list_agent_factory handler = table->handlers[child_shape_type][other_shape_type];
				children.last_slot().child = handler(&child, other, context, shared_contact_manager);
			}
			else
			{
				((c_physlib_refreshable_child_agent *)children.data[existing_index].child)->refresh(&child, other, context);
			}
		}
		else if (existing_index != NONE)
		{
			((c_physlib_refreshable_child_agent *)children.data[existing_index].child)->release();
			children.size--;
			children.data[existing_index] = children.data[children.size];
		}
		key = shape->next_key(key);
	}
}
