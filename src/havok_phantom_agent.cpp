// @flags /O2 /GL- /GX
// Phantom shapes report overlaps without generating contacts. The agent keeps the roots of both
// collidables so that each phantom receives the same pair when the overlap ends.
#include "havok_referenced_objects.h"
#include "havok_agent_table.h"
#include "havok_phantom_agent.h"
#include "havok_shape_type_names.h"

class c_havok_phantom_overlap_listener
{
public:
	virtual void slot0() = 0;
	virtual void slot1() = 0;
	virtual void slot2() = 0;
	virtual void slot3() = 0;
	virtual void slot4() = 0;
	virtual void slot5() = 0;
	virtual void slot6() = 0;
	virtual void slot7() = 0;
	virtual void slot8() = 0;
	virtual void slot9() = 0;
	virtual void slot10() = 0;
	virtual void slot11(long a, long b) = 0;
};

class c_havok_phantom_agent_view
{
public:
	virtual void slot0(int flags) = 0;

	long field_4;
	long field_8;
	long root_a;
	long root_b;
	c_havok_phantom_overlap_listener *side_a;
	c_havok_phantom_overlap_listener *side_b;
	long type_a;
	long type_b;

	void havok_phantom_agent_cleanup();
};

// Tells each phantom shape of the pair that the overlap has ended and destroys the agent.
// @retail 0x2ed770
void c_havok_phantom_agent_view::havok_phantom_agent_cleanup()
{
	if (type_a == _havok_shape_kind_contact_listener)
	{
		side_a->slot11(root_a, root_b);
	}
	if (type_b == _havok_shape_kind_contact_listener)
	{
		side_b->slot11(root_b, root_a);
	}
	slot0(1);
}

class c_havok_body_pair_listener
{
public:
	virtual void slot0() = 0;
	virtual void slot1(long a, long b) = 0;
};

// The agent uses the same empty handler for closest points and collision processing.
class c_havok_pair_query_defaults
{
public:
	virtual ~c_havok_pair_query_defaults() {}
	virtual void havok_phantom_agent_penetrations(long a, long b, long c, c_havok_body_pair_listener *listener);
	virtual void havok_phantom_agent_ignore_query(long a, long b, long c, long d);
	virtual void havok_phantom_agent_ignore_cast(long a, long b, long c, long d, long e);
};

// Reports the pair to the collector without testing the shapes.
// @retail 0x2ed7b0
void c_havok_pair_query_defaults::havok_phantom_agent_penetrations(long a, long b, long c, c_havok_body_pair_listener *listener)
{
	listener->slot1(a, b);
}

// A one-time query reports the pair without creating an agent or testing the shapes.
// @retail 0x2ed7d0
void __cdecl havok_phantom_query_penetrations(long a, long b, long c, c_havok_body_pair_listener *listener)
{
	listener->slot1(a, b);
}

// @retail 0x2ed7f0
void c_havok_pair_query_defaults::havok_phantom_agent_ignore_query(long a, long b, long c, long d)
{
}

// @retail 0x2ed800
void c_havok_pair_query_defaults::havok_phantom_agent_ignore_cast(long a, long b, long c, long d, long e)
{
}

struct s_havok_collidable_view;

class c_havok_phantom_shape_view
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void slot_4() {}
	virtual long shape_kind() const { return 0; }
	virtual void slot_6() {}
	virtual void slot_7() {}
	virtual void slot_8() {}
	virtual void slot_9() {}
	// Each phantom receives its own root first. Slot 11 uses the same order when the pair separates.
	virtual void pair_added(s_havok_collidable_view const *own, s_havok_collidable_view const *other, long collision_input) {}
};

struct s_havok_collidable_view
{
	c_havok_phantom_shape_view *shape;
	long field_4;
	long field_8;
	s_havok_collidable_view *parent;
};

class c_havok_phantom_agent_base
{
public:
	c_havok_phantom_agent_base(long manager) : contact_manager(manager) {}
	virtual ~c_havok_phantom_agent_base() {}

	long field_4;
	long contact_manager;
};

class c_havok_phantom_agent : public c_havok_phantom_agent_base
{
public:
	s_havok_collidable_view const *root_a;
	s_havok_collidable_view const *root_b;
	void *side_a;
	void *side_b;
	long type_a;
	long type_b;

	c_havok_phantom_agent(s_havok_collidable_view const *a, s_havok_collidable_view const *b, long manager);

	HAVOK_REFERENCED_NEW(0x1a)

#if GAME_BUILD
	// The PC build supplies the virtual calls in the order of the original table at 0x412be4.
	// The destructor comes first. The last two entries keep the original body order and ignore filter updates.
	virtual void get_penetrations(long a, long b, long c, c_havok_body_pair_listener *listener)
	{
		((c_havok_pair_query_defaults *)this)->c_havok_pair_query_defaults::havok_phantom_agent_penetrations(a, b, c, listener);
	}
	virtual void get_closest_points(long a, long b, long c, long d)
	{
		((c_havok_pair_query_defaults *)this)->c_havok_pair_query_defaults::havok_phantom_agent_ignore_query(a, b, c, d);
	}
	virtual void linear_cast(long a, long b, long c, long d, long e)
	{
		((c_havok_pair_query_defaults *)this)->c_havok_pair_query_defaults::havok_phantom_agent_ignore_cast(a, b, c, d, e);
	}
	virtual void process_collision(long a, long b, long c, long d)
	{
		((c_havok_pair_query_defaults *)this)->c_havok_pair_query_defaults::havok_phantom_agent_ignore_query(a, b, c, d);
	}
	virtual void cleanup() { ((c_havok_phantom_agent_view *)this)->havok_phantom_agent_cleanup(); }
	virtual void is_swapped(bool *result) { *result = false; }
	virtual void update_filter(long a, long b, long c) {}
#endif
};

inline s_havok_collidable_view const *havok_collidable_get_root(s_havok_collidable_view const *collidable)
{
	while (collidable->parent)
	{
		collidable = collidable->parent;
	}
	return collidable;
}

// Cleanup uses the saved shape kinds to decide which sides receive an end notification.
// @retail 0x2ed810
c_havok_phantom_agent::c_havok_phantom_agent(s_havok_collidable_view const *a, s_havok_collidable_view const *b, long manager)
	: c_havok_phantom_agent_base(manager)
{
	root_a = havok_collidable_get_root(a);
	root_b = havok_collidable_get_root(b);
	type_a = a->shape->shape_kind();
	type_b = b->shape->shape_kind();
}

// Each phantom receives the new pair and becomes the listener for its side.
// @retail 0x2ed8b0
c_havok_phantom_agent *__cdecl havok_phantom_agent_create(s_havok_collidable_view const *a, s_havok_collidable_view const *b, long collision_input, long manager)
{
	c_havok_phantom_agent *pair = new c_havok_phantom_agent(a, b, manager);
	if (pair->type_a == _havok_shape_kind_contact_listener)
	{
		c_havok_phantom_shape_view *shape = a->shape;
		shape->pair_added(havok_collidable_get_root(a), havok_collidable_get_root(b), collision_input);
		pair->side_a = shape;
	}
	if (pair->type_b == _havok_shape_kind_contact_listener)
	{
		c_havok_phantom_shape_view *shape = b->shape;
		shape->pair_added(havok_collidable_get_root(b), havok_collidable_get_root(a), collision_input);
		pair->side_b = shape;
	}
	return pair;
}

class c_havok_body_pair_listener;
class c_havok_phantom_agent;
c_havok_phantom_agent *__cdecl havok_phantom_agent_create(s_havok_collidable_view const *a, s_havok_collidable_view const *b, long collision_input, long manager);
void __cdecl havok_phantom_query_penetrations(long a, long b, long c, c_havok_body_pair_listener *listener);

// Phantom shapes supply neither closest points nor linear cast hits.
static void __cdecl havok_phantom_ignore_closest_points(void)
{
}

static void __cdecl havok_phantom_ignore_linear_cast(void)
{
}

// The wildcard -1 covers types 1 through 31.
// @retail 0x2ed9b0
void __cdecl havok_phantom_agent_register(s_havok_collision_dispatcher *table)
{
	s_havok_agent_callbacks handlers;
	handlers.handler[0] = (s_havok_agent_callback)havok_phantom_agent_create;
	handlers.handler[1] = (s_havok_agent_callback)havok_phantom_query_penetrations;
	handlers.handler[2] = havok_phantom_ignore_closest_points;
	handlers.handler[3] = havok_phantom_ignore_linear_cast;
	table->havok_agent_table_register_pair(&handlers, _havok_shape_kind_contact_listener, -1);
	table->havok_agent_table_register_pair(&handlers, -1, _havok_shape_kind_contact_listener);
}
