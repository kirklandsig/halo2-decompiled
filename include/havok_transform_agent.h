// A Havok transform agent handles collisions by placing the wrapped child shape in world space.
// It keeps the child agent selected for the child and the other shape.
#ifndef HAVOK_TRANSFORM_AGENT_H
#define HAVOK_TRANSFORM_AGENT_H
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
		transform.columns[0] = other.transform.columns[0];
		transform.columns[1] = other.transform.columns[1];
		transform.columns[2] = other.transform.columns[2];
		transform.columns[3] = other.transform.columns[3];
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

typedef long (__cdecl *s_havok_transform_child_factory)(s_havok_transform_agent_side const *description, c_havok_transform_type_view **other, void *dispatcher, long pair_manager);

struct s_havok_transform_factory_table
{
	char field_0[0x18c];
	s_havok_transform_child_factory handlers[1][32];
};

// The base stores the allocation size and keeps the contact manager at offset 8.
// The deleting destructor uses the shared reference cleanup and allocation tag 0x1a.
class c_havok_transform_agent_base : public c_valued_pair_query
{
public:
	c_havok_transform_agent_base(long value) : c_valued_pair_query(value) {}
};

class c_havok_transform_agent : public c_havok_transform_agent_base
{
public:
	long child_agent;

	virtual void get_penetrations(void const *a, void const *b, void const *input, void *collector);
	virtual void get_closest_points(void const *a, void const *b, void const *input, void *collector);
	virtual void cast_pair(void const *a, void const *b, void const *input, void *collector, void *start);
	virtual void process_contacts(void const *a, void const *b, void const *input, void *hits);
	virtual void cleanup();
	virtual void is_swapped(bool *result);
	virtual void update_filter(void const *a, void const *b, void *input);

	// The child inherits the wrapper's shape key and positions. Only its transform changes.
	// The child and opposing shape types select the factory that creates the agent stored in child_agent.
	__forceinline c_havok_transform_agent(s_havok_transform_agent_side const *description, c_havok_transform_type_view **other, s_havok_transform_factory_table **dispatcher, long pair_manager) :
		c_havok_transform_agent_base(pair_manager)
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
		child_agent = handler(&child, other, dispatcher, pair_manager);
	}
};

// This agent accepts pairs with the wrapped shape second.
class c_havok_transform_agent_swapped : public c_havok_transform_agent
{
public:
	__forceinline c_havok_transform_agent_swapped(c_havok_transform_type_view **other, s_havok_transform_agent_side const *description, s_havok_transform_factory_table **dispatcher, long pair_manager) :
		c_havok_transform_agent(description, other, dispatcher, pair_manager)
	{
	}

	virtual void get_penetrations(void const *a, void const *b, void const *input, void *collector);
	virtual void get_closest_points(void const *a, void const *b, void const *input, void *collector);
	virtual void cast_pair(void const *a, void const *b, void const *input, void *collector, void *start);
	virtual void process_contacts(void const *a, void const *b, void const *input, void *hits);
	virtual void cleanup();
	virtual void is_swapped(bool *result);
	virtual void update_filter(void const *a, void const *b, void *input);
};

c_havok_transform_agent *__cdecl havok_transform_agent_create(
	s_havok_transform_agent_side const *description, c_havok_transform_type_view **other,
	s_havok_transform_factory_table **dispatcher, long pair_manager);

#endif
