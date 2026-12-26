// @flags /O2 /GL-
// The list agent passes each collision query to the child agents in list order.
// Each child inherits the parent's placement and links back to the parent.

#include "layout_checks.h"
#include "havok_empty_agent_singleton.h"

struct s_havok_shape_list_entry
{
	long shape;
	long collision_filter;
};

struct s_havok_shape_list_view
{
	char unknown0[0xc];
	s_havok_shape_list_entry *entries;
};

struct s_havok_shape_list_side
{
	s_havok_shape_list_view *shape;
	long field_4;
	long placement;
};

struct s_havok_shape_list_child_side
{
	long shape;
	long key;
	long placement;
	s_havok_shape_list_side const *parent;
};

struct c_havok_shape_list_stop_collector
{
	long field_0;
	bool done;
};

// Slots 1 through 4 test penetrations, find closest points, cast the pair and collect contacts.
// Slot 5 cleans up the agent and slot 7 updates its filter.
class c_havok_shape_list_child_agent
{
public:
	virtual void slot_0() {}
	virtual void query_1(s_havok_shape_list_child_side const *child, long b, long input, c_havok_shape_list_stop_collector *collector) {}
	virtual void query_2(s_havok_shape_list_child_side const *child, long b, long input, long collector) {}
	virtual void query_3(s_havok_shape_list_child_side const *child, long b, long input, long collector, long start) {}
	virtual void query_4(s_havok_shape_list_child_side const *child, long b, long input, long hits) {}
	virtual void release() {}
	virtual void slot_6() {}
	virtual void update(s_havok_shape_list_child_side const *child, struct s_havok_shape_list_other_shape **other, struct s_havok_shape_list_query_input const *context) {}
};

struct s_havok_shape_list_other_shape
{
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void slot_4() {}
	virtual long type() { return 0; }
};

typedef c_havok_shape_list_child_agent *(__cdecl *t_havok_shape_list_child_factory)(
	s_havok_shape_list_child_side const *child, s_havok_shape_list_other_shape **other,
	s_havok_shape_list_query_input const *context, long shared_contact_manager);

struct s_havok_shape_list_create_table
{
	char unknown0[0x18c];
	// s_havok_agent_reset_view::reset sets a default factory for each pair of shape types.
	t_havok_shape_list_child_factory handlers[32][32];
};

CHECK_OFFSET(s_havok_shape_list_create_table, handlers, 0x18c);
CHECK_LAYOUT(sizeof(((s_havok_shape_list_create_table *)0)->handlers[0]) == 0x80);
CHECK_LAYOUT(sizeof(((s_havok_shape_list_create_table *)0)->handlers) == 0x1000);

struct s_havok_shape_list_filter_result
{
	bool value;

	s_havok_shape_list_filter_result(bool value_)
	{
		value = value_;
	}
};

class c_havok_shape_list_child_filter
{
public:
	virtual s_havok_shape_list_filter_result accept(s_havok_shape_list_query_input const *context,
		s_havok_shape_list_other_shape **other, s_havok_shape_list_side const *parent,
		s_havok_shape_list_view const *shape, long index) = 0;
};

struct s_havok_shape_list_query_input
{
	s_havok_shape_list_create_table *dispatcher;
	c_havok_shape_list_child_filter *filter;
};

class c_havok_shape_list_agent
{
public:
	char unknown0[8];
	long contact_manager;
	c_havok_shape_list_child_agent **children;
	long count;

	void havok_shape_list_agent_collect_contacts(s_havok_shape_list_side const *description, long b, long input, long hits);
	void havok_shape_list_agent_closest_points(s_havok_shape_list_side const *description, long b, long input, long collector);
	void havok_shape_list_agent_linear_cast(s_havok_shape_list_side const *description, long b, long input, long collector, long start);
	void havok_shape_list_agent_penetrations(s_havok_shape_list_side const *description, long b, long input, c_havok_shape_list_stop_collector *collector);
	void havok_shape_list_agent_update_filter(s_havok_shape_list_side const *description, s_havok_shape_list_other_shape **other, s_havok_shape_list_query_input const *context);
};

// All children contribute contacts to the same hit array.
// @retail 0x2eda30
void c_havok_shape_list_agent::havok_shape_list_agent_collect_contacts(s_havok_shape_list_side const *description, long other_body, long input, long hits)
{
	s_havok_shape_list_child_side child;
	s_havok_shape_list_view const *shape = description->shape;
	child.parent = description;
	child.placement = description->placement;
	long n = count;
	c_havok_shape_list_child_agent **list = children;
	for (long i = 0; i < n; i++)
	{
		child.shape = shape->entries[i].shape;
		child.key = i;
		(*list)->query_4(&child, other_body, input, hits);
		list++;
	}
}

// All child agents share a collector for closest points.
// @retail 0x2eda90
void c_havok_shape_list_agent::havok_shape_list_agent_closest_points(s_havok_shape_list_side const *description, long other_body, long input, long output_collector)
{
	s_havok_shape_list_child_side child;
	s_havok_shape_list_view const *shape = description->shape;
	child.parent = description;
	child.placement = description->placement;
	long n = count;
	c_havok_shape_list_child_agent **list = children;
	for (long i = 0; i < n; i++)
	{
		child.shape = shape->entries[i].shape;
		child.key = i;
		(*list)->query_2(&child, other_body, input, output_collector);
		list++;
	}
}

// The optional second collector receives hits at the start of the cast.
// @retail 0x2edaf0
void c_havok_shape_list_agent::havok_shape_list_agent_linear_cast(s_havok_shape_list_side const *description, long other, long query, long collector, long start_collector)
{
	s_havok_shape_list_child_side child;
	s_havok_shape_list_view const *shape = description->shape;
	child.parent = description;
	child.placement = description->placement;
	long n = count;
	c_havok_shape_list_child_agent **list = children;
	for (long i = 0; i < n; i++)
	{
		child.shape = shape->entries[i].shape;
		child.key = i;
		(*list)->query_3(&child, other, query, collector, start_collector);
		list++;
	}
}

// Tests a shape list for overlap through its child agents until the collector has enough.
// @retail 0x2edb60
void c_havok_shape_list_agent::havok_shape_list_agent_penetrations(s_havok_shape_list_side const *description, long other_body, long input, c_havok_shape_list_stop_collector *collector)
{
	s_havok_shape_list_child_side child;
	s_havok_shape_list_view const *shape = description->shape;
	child.parent = description;
	child.placement = description->placement;
	for (long i = 0; i < count; i++)
	{
		child.shape = shape->entries[i].shape;
		child.key = i;
		children[i]->query_1(&child, other_body, input, collector);
		if (collector->done)
		{
			break;
		}
	}
}

// Newly accepted children get an agent chosen by the two shape types. Rejected children
// release their agents and take the shared empty agent. Other active agents update in place.
// @retail 0x2edbd0
void c_havok_shape_list_agent::havok_shape_list_agent_update_filter(s_havok_shape_list_side const *description, s_havok_shape_list_other_shape **other, s_havok_shape_list_query_input const *context)
{
	s_havok_shape_list_child_side child;
	s_havok_shape_list_view const *shape = description->shape;
	child.parent = description;
	child.placement = description->placement;
	for (long i = 0; i < count; i++)
	{
		child.shape = shape->entries[i].shape;
		child.key = i;
		if (context->filter->accept(context, other, description, shape, i).value)
		{
			c_havok_shape_list_child_agent *agent = children[i];
			if ((s_havok_empty_agent_storage *)agent == havok_get_empty_pair_agent())
			{
				long shared_contact_manager = contact_manager;
				s_havok_shape_list_create_table *table = context->dispatcher;
				long child_type = ((s_havok_shape_list_other_shape *)child.shape)->type();
				long other_type = (*other)->type();
				t_havok_shape_list_child_factory handler = table->handlers[child_type][other_type];
				c_havok_shape_list_child_agent **slot = &children[i];
				*slot = handler(&child, other, context, shared_contact_manager);
			}
			else
			{
				agent->update(&child, other, context);
			}
		}
		else
		{
			c_havok_shape_list_child_agent *agent = children[i];
			if ((s_havok_empty_agent_storage *)agent != havok_get_empty_pair_agent())
			{
				agent->release();
				c_havok_shape_list_child_agent **slot = &children[i];
				*slot = (c_havok_shape_list_child_agent *)havok_get_empty_pair_agent();
			}
		}
	}
}
