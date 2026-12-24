// @flags /O2 /GL-
// Havok (third-party physics library): a list of child objects that passes a
// query on to each child, with a description of the child (its key from the
// parent's table, its index, and the parent's description).

#include <stddef.h>

struct s_havok_shape_list_entry
{
	long key;
	long value;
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
	long key;
	long index;
	long placement;
	s_havok_shape_list_side const *parent;
};

struct c_havok_shape_list_stop_collector
{
	long field_0;
	bool done;
};

class c_havok_shape_list_child_agent
{
public:
	virtual void slot_0() {}
	virtual void query_1(s_havok_shape_list_child_side const *child, long arg_1, long arg_2, c_havok_shape_list_stop_collector *collector) {}
	virtual void query_2(s_havok_shape_list_child_side const *child, long arg_1, long arg_2, long arg_3) {}
	virtual void query_3(s_havok_shape_list_child_side const *child, long arg_1, long arg_2, long arg_3, long arg_4) {}
	virtual void query_4(s_havok_shape_list_child_side const *child, long arg_1, long arg_2, long arg_3) {}
	virtual void release() {}
	virtual void slot_6() {}
	virtual void update(s_havok_shape_list_child_side const *child, struct s_havok_shape_list_other_shape **other, struct s_havok_shape_list_query_input const *context) {}
};

struct s_havok_empty_agent_storage;
s_havok_empty_agent_storage *__cdecl havok_get_empty_pair_agent();

struct s_havok_shape_list_other_shape
{
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void slot_4() {}
	virtual long type() { return 0; }
};

typedef c_havok_shape_list_child_agent *(__cdecl *t_havok_shape_list_child_factory)(s_havok_shape_list_child_side const *child, s_havok_shape_list_other_shape **other, s_havok_shape_list_query_input const *context, long arg_3);

struct s_havok_shape_list_create_table
{
	char unknown0[0x18c];
	// Retail 0x2e5990 initializes 32 rows of 32 four-byte entries.
	t_havok_shape_list_child_factory handlers[32][32];
};

typedef char assert_dispatcher_2edbd0_offset[(offsetof(s_havok_shape_list_create_table, handlers) == 0x18c) ? 1 : -1];
typedef char assert_dispatcher_2edbd0_row[(sizeof(((s_havok_shape_list_create_table *)0)->handlers[0]) == 0x80) ? 1 : -1];
typedef char assert_dispatcher_2edbd0_table[(sizeof(((s_havok_shape_list_create_table *)0)->handlers) == 0x1000) ? 1 : -1];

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
	virtual s_havok_shape_list_filter_result accept(s_havok_shape_list_query_input const *context, s_havok_shape_list_other_shape **other, s_havok_shape_list_side const *parent, s_havok_shape_list_view const *shape, long index) = 0;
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

	void havok_shape_list_agent_collect_contacts(s_havok_shape_list_side const *description, long arg_1, long arg_2, long arg_3);
	void havok_shape_list_agent_closest_points(s_havok_shape_list_side const *description, long arg_1, long arg_2, long arg_3);
	void havok_shape_list_agent_linear_cast(s_havok_shape_list_side const *description, long arg_1, long arg_2, long arg_3, long arg_4);
	void havok_shape_list_agent_penetrations(s_havok_shape_list_side const *description, long arg_1, long arg_2, c_havok_shape_list_stop_collector *collector);
	void havok_shape_list_agent_update_filter(s_havok_shape_list_side const *description, s_havok_shape_list_other_shape **other, s_havok_shape_list_query_input const *context);
};

// Collects the contacts of a shape list through its child agents.
// @retail 0x2eda30
void c_havok_shape_list_agent::havok_shape_list_agent_collect_contacts(s_havok_shape_list_side const *description, long arg_1, long arg_2, long arg_3)
{
	s_havok_shape_list_child_side child;
	s_havok_shape_list_view const *shape = description->shape;
	child.parent = description;
	child.placement = description->placement;
	long n = count;
	c_havok_shape_list_child_agent **list = children;
	for (long i = 0; i < n; i++)
	{
		child.key = shape->entries[i].key;
		child.index = i;
		(*list)->query_4(&child, arg_1, arg_2, arg_3);
		list++;
	}
}

// Finds closest points to a shape list through its child agents.
// @retail 0x2eda90
void c_havok_shape_list_agent::havok_shape_list_agent_closest_points(s_havok_shape_list_side const *description, long arg_1, long arg_2, long arg_3)
{
	s_havok_shape_list_child_side child;
	s_havok_shape_list_view const *shape = description->shape;
	child.parent = description;
	child.placement = description->placement;
	long n = count;
	c_havok_shape_list_child_agent **list = children;
	for (long i = 0; i < n; i++)
	{
		child.key = shape->entries[i].key;
		child.index = i;
		(*list)->query_2(&child, arg_1, arg_2, arg_3);
		list++;
	}
}

// Casts along a path against a shape list through its child agents.
// @retail 0x2edaf0
void c_havok_shape_list_agent::havok_shape_list_agent_linear_cast(s_havok_shape_list_side const *description, long arg_1, long arg_2, long arg_3, long arg_4)
{
	s_havok_shape_list_child_side child;
	s_havok_shape_list_view const *shape = description->shape;
	child.parent = description;
	child.placement = description->placement;
	long n = count;
	c_havok_shape_list_child_agent **list = children;
	for (long i = 0; i < n; i++)
	{
		child.key = shape->entries[i].key;
		child.index = i;
		(*list)->query_3(&child, arg_1, arg_2, arg_3, arg_4);
		list++;
	}
}

// Tests a shape list for overlap through its child agents until the collector has enough.
// @retail 0x2edb60
void c_havok_shape_list_agent::havok_shape_list_agent_penetrations(s_havok_shape_list_side const *description, long arg_1, long arg_2, c_havok_shape_list_stop_collector *collector)
{
	s_havok_shape_list_child_side child;
	s_havok_shape_list_view const *shape = description->shape;
	child.parent = description;
	child.placement = description->placement;
	for (long i = 0; i < count; i++)
	{
		child.key = shape->entries[i].key;
		child.index = i;
		children[i]->query_1(&child, arg_1, arg_2, collector);
		if (collector->done)
		{
			break;
		}
	}
}

// keeps one child object for each child the filter accepts, made by the
// handler a table picks by the two shapes' types, and lets go of the rest
// @retail 0x2edbd0
void c_havok_shape_list_agent::havok_shape_list_agent_update_filter(s_havok_shape_list_side const *description, s_havok_shape_list_other_shape **other, s_havok_shape_list_query_input const *context)
{
	s_havok_shape_list_child_side child;
	s_havok_shape_list_view const *shape = description->shape;
	child.parent = description;
	child.placement = description->placement;
	for (long i = 0; i < count; i++)
	{
		child.key = shape->entries[i].key;
		child.index = i;
		if (context->filter->accept(context, other, description, shape, i).value)
		{
			c_havok_shape_list_child_agent *agent = children[i];
			if ((s_havok_empty_agent_storage *)agent == havok_get_empty_pair_agent())
			{
				long arg_3 = contact_manager;
				s_havok_shape_list_create_table *table = context->dispatcher;
				long first = ((s_havok_shape_list_other_shape *)child.key)->type();
				long second = (*other)->type();
				t_havok_shape_list_child_factory handler = table->handlers[first][second];
				c_havok_shape_list_child_agent **slot = &children[i];
				*slot = handler(&child, other, context, arg_3);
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
