// @flags /O2 /GL- /GX
// Havok (third-party physics library): a pair that tells both sides about
// each other, and calls passed on to a listener.
#include "havok_referenced_objects.h"
#include "havok_agent_table.h"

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
	if (type_a == 0x16)
	{
		side_a->slot11(root_a, root_b);
	}
	if (type_b == 0x16)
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

// the first handlers of the pair's vtable (retail 0x412be4: its destructor,
// then havok_phantom_agent_penetrations, havok_phantom_agent_ignore_query, havok_phantom_agent_ignore_cast, havok_phantom_agent_ignore_query again and havok_phantom_agent_cleanup); the two
// that do nothing are reached only through vtables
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

// Reports a pair with a phantom shape to the collector without a kept agent or a test.
// @retail 0x2ed7d0
void __cdecl havok_phantom_query_penetrations(long a, long b, long c, c_havok_body_pair_listener *listener)
{
	listener->slot1(a, b);
}

// Does nothing, as phantom shapes give no closest points or contacts.
// @retail 0x2ed7f0
void c_havok_pair_query_defaults::havok_phantom_agent_ignore_query(long a, long b, long c, long d)
{
}

// Does nothing, as phantom shapes take no part in casts.
// @retail 0x2ed800
void c_havok_pair_query_defaults::havok_phantom_agent_ignore_cast(long a, long b, long c, long d, long e)
{
}

// a pair's starting state, as its constructor sets it: the pair object of
// havok_phantom_agent_cleanup seen from its own class, whose first virtual is its destructor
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
	// told of a new pair this shape takes part in: its own root, then the
	// other side's (the pair's removal reaches slot 11 of the same table)
	virtual void pair_added(s_havok_collidable_view const *own, s_havok_collidable_view const *other, long arg_2) {}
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
	c_havok_phantom_agent_base(long value) : contact_manager(value) {}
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

	c_havok_phantom_agent(s_havok_collidable_view const *a, s_havok_collidable_view const *b, long value);

	REFERENCED_NEW_2D88A0(0x1a)

#if GAME_BUILD
	// The whole game calls this object through its table. Retail's (0x412be4)
	// holds, after the destructor, havok_phantom_agent_penetrations, havok_phantom_agent_ignore_query, havok_phantom_agent_ignore_cast, havok_phantom_agent_ignore_query
	// again, havok_phantom_agent_cleanup, 0x2fe820 and 0x2dae30 (which does nothing with its
	// three arguments); each entry here hands the call to that function.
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
	virtual void is_symmetric(bool *result) { *result = false; }
	virtual void update_filter(long a, long b, long c) {}
#endif
};

// the outermost collidable a collidable hangs from
inline s_havok_collidable_view const *havok_collidable_get_root(s_havok_collidable_view const *collidable)
{
	while (collidable->parent)
	{
		collidable = collidable->parent;
	}
	return collidable;
}

// Remembers both sides of a phantom pair so that the phantom can be told when the overlap ends.
// @retail 0x2ed810
c_havok_phantom_agent::c_havok_phantom_agent(s_havok_collidable_view const *a, s_havok_collidable_view const *b, long value)
	: c_havok_phantom_agent_base(value)
{
	root_a = havok_collidable_get_root(a);
	root_b = havok_collidable_get_root(b);
	type_a = a->shape->shape_kind();
	type_b = b->shape->shape_kind();
}

// a new pair of collidables: a shape of kind 0x16 on either side is told of
// it and kept as that side's listener
// @retail 0x2ed8b0
c_havok_phantom_agent *__cdecl havok_phantom_agent_create(s_havok_collidable_view const *a, s_havok_collidable_view const *b, long arg_2, long value)
{
	c_havok_phantom_agent *pair = new c_havok_phantom_agent(a, b, value);
	if (pair->type_a == 0x16)
	{
		c_havok_phantom_shape_view *shape = a->shape;
		shape->pair_added(havok_collidable_get_root(a), havok_collidable_get_root(b), arg_2);
		pair->side_a = shape;
	}
	if (pair->type_b == 0x16)
	{
		c_havok_phantom_shape_view *shape = b->shape;
		shape->pair_added(havok_collidable_get_root(b), havok_collidable_get_root(a), arg_2);
		pair->side_b = shape;
	}
	return pair;
}

class c_havok_body_pair_listener;
class c_havok_phantom_agent;
c_havok_phantom_agent *__cdecl havok_phantom_agent_create(s_havok_collidable_view const *a, s_havok_collidable_view const *b, long arg_2, long value);
void __cdecl havok_phantom_query_penetrations(long a, long b, long c, c_havok_body_pair_listener *listener);
// the pair's last two handlers do nothing (retail's linker folded them, with
// the game's own empty functions, into 0x175f40)
static void __cdecl havok_phantom_ignore_closest_points(void)
{
}

static void __cdecl havok_phantom_ignore_linear_cast(void)
{
}

// registers handlers for pairs of shape types, each pair both ways round
// where the pair differs
// @retail 0x2ed9b0
void __cdecl havok_phantom_agent_register(s_havok_collision_dispatcher *table)
{
	s_havok_agent_callbacks handlers;
	handlers.handler[0] = (s_havok_agent_callback)havok_phantom_agent_create;
	handlers.handler[1] = (s_havok_agent_callback)havok_phantom_query_penetrations;
	handlers.handler[2] = havok_phantom_ignore_closest_points;
	handlers.handler[3] = havok_phantom_ignore_linear_cast;
	table->havok_agent_table_register_pair(&handlers, 22, -1);
	table->havok_agent_table_register_pair(&handlers, -1, 22);
}
