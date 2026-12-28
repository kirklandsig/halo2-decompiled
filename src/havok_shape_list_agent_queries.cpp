// @flags /O2 /GL- /GX
// A shape list is a collision shape made of child shapes. Its agent, the object that handles collisions between the
// list and another body, holds one agent per child and passes each query to them in list order.
// Each child inherits the parent's placement and links back to the parent.
// A collector receives hits as each child reports them.
// The four queries begin at havok_shape_list_agent_collect_contacts.
// havok_shape_list_agent_update_filter creates, updates or releases agents as the filter changes.
// The types before them are this file's views of the list, the bodies, the dispatcher and the filter. Those that
// name a counterpart have the layout of that type in havok_shape_list_agent.h.

#include "havok_shape_list_agent.h"
#include "layout_checks.h"
#include "shape_user_value.h"
#include "havok_empty_agent_singleton.h"

// The list itself. Its counterpart is c_havok_indexed_shape_list.
struct s_havok_shape_list_view
{
	c_havok_shape_user_value shape_header;
	s_havok_list_child_entry *entries;
};

// The body that holds the list. Its counterpart is s_havok_list_parent_body.
struct s_havok_shape_list_body
{
	s_havok_shape_list_view *shape;
	long key;
	long placement;
};

// One child of the list as a body of its own. Its counterpart is s_havok_list_child_body.
struct s_havok_shape_list_child_body
{
	long shape;
	long key;
	long placement;
	s_havok_shape_list_body const *parent;
};

// The agent of one child and the other body.
// The query arguments passed as longs hold addresses. The two placeholders reserve
// slots 0 and 6 for the deleting destructor and the body order query.
// Slot 5 cleans up the agent and slot 7 updates its filter.
class c_havok_list_child_agent
{
public:
	virtual void unused_deleting_destructor_slot() {}
	virtual void get_penetrations(s_havok_shape_list_child_body const *child, long other_body, long input,
		c_havok_shape_list_stop_collector *collector) {}
	virtual void get_closest_points(s_havok_shape_list_child_body const *child, long other_body, long input, long collector) {}
	virtual void cast_pair(s_havok_shape_list_child_body const *child, long other_body, long input,
		long collector, long start_collector) {}
	virtual void process_contacts(s_havok_shape_list_child_body const *child, long other_body, long input, long hits) {}
	virtual void release() {}
	virtual void unused_is_swapped_slot() {}
	virtual void update(s_havok_shape_list_child_body const *child, s_havok_shape_list_dispatch_shape **other,
		s_havok_shape_list_query_input const *context) {}
};

// Both shapes supply a type for the dispatcher to choose the child agent.
struct s_havok_shape_list_dispatch_shape
{
	virtual void unused_destructor_slot() {}
	virtual void unused_copy_name_slot() {}
	virtual void unused_set_name_slot() {}
	virtual void unused_get_type_descriptor_slot() {}
	virtual void unused_add_referenced_object_slot() {}
	virtual long type() { return 0; }
};

typedef c_havok_list_child_agent *(__cdecl *t_havok_shape_list_child_factory)(
	s_havok_shape_list_child_body const *child, s_havok_shape_list_dispatch_shape **other,
	s_havok_shape_list_query_input const *context, long shared_contact_manager);

// The dispatcher, the table that finds the factory of an agent by the two shape types. Its counterpart is
// s_havok_list_agent_dispatcher.
struct s_havok_shape_list_create_table
{
	s_havok_list_dispatcher_header header;
	// s_havok_agent_reset_view::reset sets a default factory for each pair of shape types.
	t_havok_shape_list_child_factory handlers[s_havok_collision_dispatcher::k_havok_shape_type_count]
		[s_havok_collision_dispatcher::k_havok_shape_type_count];
};

CHECK_OFFSET(s_havok_shape_list_create_table, handlers, 0x18c);
CHECK_LAYOUT(sizeof(((s_havok_shape_list_create_table *)0)->handlers[0]) == 0x80);
CHECK_LAYOUT(sizeof(((s_havok_shape_list_create_table *)0)->handlers) == 0x1000);

// The filter's answer: true for a child that can collide with the other body.
struct s_havok_shape_list_filter_result
{
	bool value;

	s_havok_shape_list_filter_result(bool value_)
	{
		value = value_;
	}
};

// The collision filter. It answers for one child of the list, given by its index.
class c_havok_shape_list_child_filter
{
public:
	virtual s_havok_shape_list_filter_result accept(s_havok_shape_list_query_input const *context,
		s_havok_shape_list_dispatch_shape **other, s_havok_shape_list_body const *parent,
		s_havok_shape_list_view const *shape, long index) = 0;
};

// The part of a query's input that the filter update reads. Its counterpart is s_havok_list_agent_context.
struct s_havok_shape_list_query_input
{
	s_havok_shape_list_create_table *dispatcher;
	c_havok_shape_list_child_filter *filter;
};

// Collects contacts between the list's children and the other body in one hit array.
// The empty agent adds no contacts.
// @retail 0x2eda30
void c_havok_shape_list_agent::havok_shape_list_agent_collect_contacts(s_havok_shape_list_body const *list_body, long other_body, long input, long hits)
{
	s_havok_shape_list_child_body child;
	s_havok_shape_list_view const *shape = list_body->shape;
	child.parent = list_body;
	child.placement = list_body->placement;
	long agent_count = children.size;
	c_havok_list_child_agent **next_agent = children.data;
	for (long i = 0; i < agent_count; i++)
	{
		child.shape = shape->entries[i].shape;
		child.key = i;
		(*next_agent)->process_contacts(&child, other_body, input, hits);
		next_agent++;
	}
}

// Finds the closest points between each child and the other body.
// All child agents send their results to the same collector.
// @retail 0x2eda90
void c_havok_shape_list_agent::havok_shape_list_agent_closest_points(s_havok_shape_list_body const *list_body, long other_body, long input, long output_collector)
{
	s_havok_shape_list_child_body child;
	s_havok_shape_list_view const *shape = list_body->shape;
	child.parent = list_body;
	child.placement = list_body->placement;
	long agent_count = children.size;
	c_havok_list_child_agent **next_agent = children.data;
	for (long i = 0; i < agent_count; i++)
	{
		child.shape = shape->entries[i].shape;
		child.key = i;
		(*next_agent)->get_closest_points(&child, other_body, input, output_collector);
		next_agent++;
	}
}

// Sweeps each child against the other body and sends all hits along the path to one collector.
// The optional second collector receives hits at the start of the cast.
// @retail 0x2edaf0
void c_havok_shape_list_agent::havok_shape_list_agent_linear_cast(s_havok_shape_list_body const *list_body, long other, long query, long collector, long start_collector)
{
	s_havok_shape_list_child_body child;
	s_havok_shape_list_view const *shape = list_body->shape;
	child.parent = list_body;
	child.placement = list_body->placement;
	long agent_count = children.size;
	c_havok_list_child_agent **next_agent = children.data;
	for (long i = 0; i < agent_count; i++)
	{
		child.shape = shape->entries[i].shape;
		child.key = i;
		(*next_agent)->cast_pair(&child, other, query, collector, start_collector);
		next_agent++;
	}
}

// Tests a shape list for overlap through its child agents until the collector has enough.
// @retail 0x2edb60
void c_havok_shape_list_agent::havok_shape_list_agent_penetrations(s_havok_shape_list_body const *list_body, long other_body, long input, c_havok_shape_list_stop_collector *collector)
{
	s_havok_shape_list_child_body child;
	s_havok_shape_list_view const *shape = list_body->shape;
	child.parent = list_body;
	child.placement = list_body->placement;
	for (long i = 0; i < children.size; i++)
	{
		child.shape = shape->entries[i].shape;
		child.key = i;
		children.data[i]->get_penetrations(&child, other_body, input, collector);
		if (collector->done)
		{
			break;
		}
	}
}

// Checks each child against the current collision filter and updates its agent.
// The argument other points to the partner body's shape pointer.
// Newly accepted children get an agent chosen by the two shape types.
// Newly rejected children release their agents and take the shared empty agent.
// Children that remain accepted update their agents in place.
// @retail 0x2edbd0
void c_havok_shape_list_agent::havok_shape_list_agent_update_filter(s_havok_shape_list_body const *list_body, s_havok_shape_list_dispatch_shape **other, s_havok_shape_list_query_input const *context)
{
	s_havok_shape_list_child_body child;
	s_havok_shape_list_view const *shape = list_body->shape;
	child.parent = list_body;
	child.placement = list_body->placement;
	for (long i = 0; i < children.size; i++)
	{
		child.shape = shape->entries[i].shape;
		child.key = i;
		if (context->filter->accept(context, other, list_body, shape, i).value)
		{
			c_havok_list_child_agent *agent = children.data[i];
			// The empty agent's address marks a slot that needs a new agent.
			if ((s_havok_empty_agent_storage *)agent == havok_get_empty_pair_agent())
			{
				long shared_contact_manager = contact_manager;
				s_havok_shape_list_create_table *table = context->dispatcher;
				// The child body stores its shape pointer as a word.
				long child_type = ((s_havok_shape_list_dispatch_shape *)child.shape)->type();
				long other_type = (*other)->type();
				t_havok_shape_list_child_factory handler = table->handlers[child_type][other_type];
				c_havok_list_child_agent **slot = &children.data[i];
				*slot = handler(&child, other, context, shared_contact_manager);
			}
			else
			{
				agent->update(&child, other, context);
			}
		}
		else
		{
			c_havok_list_child_agent *agent = children.data[i];
			// The shared empty agent stays in place if the filter still rejects this child.
			if ((s_havok_empty_agent_storage *)agent != havok_get_empty_pair_agent())
			{
				agent->release();
				c_havok_list_child_agent **slot = &children.data[i];
				*slot = (c_havok_list_child_agent *)havok_get_empty_pair_agent();
			}
		}
	}
}
