#ifndef HAVOK_TRANSFORM_AGENT_H
#define HAVOK_TRANSFORM_AGENT_H
// Havok (third-party physics library): an object created for a pair of
// shapes, which moves the first's placement into world space and keeps what
// the handler a table picks by the two shapes' types returns.
#include "pair_agent_base.h"
#include "havok_shape_extents.h"

class c_havok_transform_type_view
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void slot_4() {}
	virtual long type() { return 0; }
};

struct s_havok_transform_wrapper_view
{
	char field_0[0xc];
	c_havok_transform_type_view *child;
	s_extent_transform transform;
};

struct s_havok_transform_agent_placement
{
	__m128 previous_position;
	__m128 current_position;
	s_extent_transform transform;

	s_havok_transform_agent_placement(s_havok_transform_agent_placement const &other)
	{
		previous_position = other.previous_position;
		current_position = other.current_position;
		transform.rows[0] = other.transform.rows[0];
		transform.rows[1] = other.transform.rows[1];
		transform.rows[2] = other.transform.rows[2];
		transform.rows[3] = other.transform.rows[3];
	}
};

struct s_havok_transform_agent_side
{
	s_havok_transform_wrapper_view const *shape;
	long shape_key;
	s_havok_transform_agent_placement const *placement;
	s_havok_transform_agent_side const *parent;

	s_havok_transform_agent_side(s_havok_transform_agent_side const *parent_, s_havok_transform_agent_placement const *placement_, s_havok_transform_wrapper_view const *shape_)
	{
		placement = placement_;
		parent = parent_;
		shape_key = parent->shape_key;
		shape = shape_;
	}
};

typedef long (__cdecl *s_havok_transform_child_factory)(s_havok_transform_agent_side const *description, c_havok_transform_type_view **other, void *dispatcher, long arg_3);

struct s_havok_transform_factory_table
{
	char field_0[0x18c];
	s_havok_transform_child_factory handlers[1][32];
};

// The pair keeps the allocator's size and the factory argument at +8.
// Its deleting destructor uses the shared reference teardown and tag 0x1a.
class c_havok_transform_agent_base : public c_valued_pair_query
{
public:
	c_havok_transform_agent_base(long value) : c_valued_pair_query(value) {}
};

class c_havok_transform_agent : public c_havok_transform_agent_base
{
public:
	long result;

	virtual void get_penetrations(void const *a, void const *b, void const *input, void *collector);
	virtual void get_closest_points(void const *a, void const *b, void const *input, void *collector);
	virtual void cast_pair(void const *a, void const *b, void const *input, void *collector, void *start);
	virtual void process_contacts(void const *a, void const *b, void const *input, void *hits);
	virtual void cleanup();
	virtual void is_symmetric(bool *result);
	virtual void update_filter(void const *a, void const *b, void *input);

	__forceinline c_havok_transform_agent(s_havok_transform_agent_side const *description, c_havok_transform_type_view **other, s_havok_transform_factory_table **dispatcher, long arg_3) :
		c_havok_transform_agent_base(arg_3)
	{
		s_havok_transform_wrapper_view const *shape = description->shape;
		c_havok_transform_type_view *inner_shape = shape->child;
		s_havok_transform_agent_placement placement(*description->placement);
		placement.transform.compose(&description->placement->transform, &shape->transform);
		s_havok_transform_agent_side child(description, &placement, (s_havok_transform_wrapper_view const *)inner_shape);
		s_havok_transform_factory_table *table = *dispatcher;
		long first = inner_shape->type();
		long second = (*other)->type();
		s_havok_transform_child_factory handler = table->handlers[first][second];
		result = handler(&child, other, dispatcher, arg_3);
	}
};

// the same with the two shapes the other way round
class c_havok_transform_agent_swapped : public c_havok_transform_agent
{
public:
	__forceinline c_havok_transform_agent_swapped(c_havok_transform_type_view **other, s_havok_transform_agent_side const *description, s_havok_transform_factory_table **dispatcher, long arg_3) :
		c_havok_transform_agent(description, other, dispatcher, arg_3)
	{
	}

	// Retail 0x412bc4 dispatches queries with the wrapped shape second.
	virtual void get_penetrations(void const *a, void const *b, void const *input, void *collector);
	virtual void get_closest_points(void const *a, void const *b, void const *input, void *collector);
	virtual void cast_pair(void const *a, void const *b, void const *input, void *collector, void *start);
	virtual void process_contacts(void const *a, void const *b, void const *input, void *hits);
	virtual void cleanup();
	virtual void is_symmetric(bool *result);
	virtual void update_filter(void const *a, void const *b, void *input);
};

#endif
