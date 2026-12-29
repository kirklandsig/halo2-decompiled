// @flags /O2 /GL- /GX
// Creating the agent of a shape collection and another shape with the agents of its children, and releasing it.
#include "physlib_collection_agent.h"
#include "layout_checks.h"

CHECK_LAYOUT(offsetof(c_physlib_collection_agent, children) + offsetof(s_physlib_keyed_agent_array, data) ==
		offsetof(c_physlib_keyed_agent_owner, entries) &&
	offsetof(c_physlib_collection_agent, children) + offsetof(s_physlib_keyed_agent_array, size) ==
		offsetof(c_physlib_keyed_agent_owner, count) &&
	sizeof(s_physlib_keyed_child_agent) == 8);

// Releases the child agents and destroys this one. The general multisphere agents end through the same function.
void c_physlib_collection_agent::cleanup()
{
	((c_physlib_keyed_agent_owner *)this)->physlib_collection_agent_cleanup();
}

// Makes an agent for each child that the filter accepts, with the function the dispatcher has for the types
// of the child and the other shape. A child for which that function makes no agent is left out.
// The parameter other points to the opposing body, whose first word is its shape pointer.
// The body record and the filter are shared with the shape list agent and type the shape as a shape list.
// The shape here is a collection, so the code casts it and visits its children by key.
// @retail 0x2ec680
c_physlib_collection_agent::c_physlib_collection_agent(s_physlib_list_parent_body const *collection_body, c_physlib_child_dispatch_shape **other, s_physlib_list_agent_context const *context, long shared_contact_manager) :
	c_physlib_collection_agent_base(shared_contact_manager)
{
	s_physlib_list_child_body child;
	s_physlib_collection_child_buffer buffer;
	child.parent = collection_body;
	child.placement = collection_body->placement;
	c_physlib_keyed_shape_collection const *shape = (c_physlib_keyed_shape_collection const *)collection_body->shape;
	long count = shape->child_count();
	children.ensure_capacity(count);
	long key = shape->first_key();
	for (long i = 0; i < count; i++)
	{
		child.shape = (long)shape->child(key, &buffer);
		child.key = key;
		if (context->filter->accept(context, other, collection_body, (c_physlib_indexed_shape_list const *)shape, key).value)
		{
			s_physlib_list_agent_dispatcher *table = context->dispatcher;
			long child_shape_type = ((c_physlib_child_dispatch_shape *)child.shape)->type();
			long other_shape_type = (*other)->type();
			s_physlib_list_agent_factory handler = table->handlers[child_shape_type][other_shape_type];
			c_physlib_list_child_agent *child_agent = handler(&child, other, context, shared_contact_manager);
			if (child_agent)
			{
				s_physlib_keyed_child_agent &slot = children.next_slot();
				slot.child = child_agent;
				slot.key = key;
			}
		}
		key = shape->next_key(key);
	}
}
