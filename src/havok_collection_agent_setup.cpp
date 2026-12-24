// @flags /O2 /GL- /GX
// Havok (third-party physics library): the constructor of a list of child
// objects for a shape that hands out its children by key: one object per
// child the filter accepts and the handler a table picks by the two shapes'
// types makes, kept with the child's key.
#include "havok_collection_agent.h"
#include <stddef.h>

// the collection operation havok_collection_agent_cleanup: every child's object let go, then the
// collection destroyed through its own deleting slot
struct s_havok_collection_agent_entry;
class c_havok_keyed_agent_owner
{
public:
	virtual void slot0(int flags) = 0;
	long field_4;
	long field_8;
	s_havok_collection_agent_entry *entries;
	int count;
	void havok_collection_agent_cleanup();
};

typedef char assert_keyed_list_children[
	offsetof(c_havok_collection_agent, children) + offsetof(s_havok_keyed_agent_array, data) == offsetof(c_havok_keyed_agent_owner, entries) &&
	offsetof(c_havok_collection_agent, children) + offsetof(s_havok_keyed_agent_array, size) == offsetof(c_havok_keyed_agent_owner, count) &&
	sizeof(s_havok_keyed_child_agent) == 8 ? 1 : -1];

// Slot 5 of retail's tables 0x412b60 and 0x412b80 is havok_collection_agent_cleanup itself, which
// the multisphere agents' tables share.
void c_havok_collection_agent::cleanup()
{
	((c_havok_keyed_agent_owner *)this)->havok_collection_agent_cleanup();
}

// Retains one agent for each accepted child key and forwards collision queries to those agents.
// @retail 0x2ec680
c_havok_collection_agent::c_havok_collection_agent(s_havok_list_parent_body const *description, c_havok_child_dispatch_shape **other, s_havok_list_agent_context const *context, long arg_3) :
	c_havok_collection_agent_base(arg_3)
{
	s_havok_list_child_body child;
	s_havok_collection_child_buffer buffer;
	child.parent = description;
	child.placement = description->placement;
	c_havok_keyed_shape_collection const *shape = (c_havok_keyed_shape_collection const *)description->shape;
	long count = shape->child_count();
	children.ensure_capacity(count);
	long key = shape->first_key();
	for (long i = 0; i < count; i++)
	{
		child.key = (long)shape->child(key, &buffer);
		child.index = key;
		if (context->filter->accept(context, other, description, (c_havok_indexed_shape_list const *)shape, key).value)
		{
			s_havok_list_agent_dispatcher *table = context->dispatcher;
			long first = ((c_havok_child_dispatch_shape *)child.key)->type();
			long second = (*other)->type();
			s_havok_list_agent_factory handler = table->handlers[first][second];
			c_havok_list_child_agent *made = handler(&child, other, context, arg_3);
			if (made)
			{
				s_havok_keyed_child_agent &slot = children.next_slot();
				slot.child = made;
				slot.key = key;
			}
		}
		key = shape->next_key(key);
	}
}
