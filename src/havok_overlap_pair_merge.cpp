// @flags /O2 /GL-
// Havok (third-party physics library): adding a new pair of overlapping
// objects while merging it into a list of pairs sorted by the two objects'
// ids: the old pairs that sort before it are copied across, a pair already
// there is skipped, the islands of the two objects are told, and the pair
// gets the agent the dispatcher's tables pick for the two shapes.

class hkBool
{
public:
	hkBool() {}

	char m_bool;
};

class c_havok_body_group;

class hkWorld
{
public:
	void havok_world_activate_island(c_havok_body_group *island);
};

class c_havok_island_merge_queue
{
public:
	void havok_world_queue_island_merge(long first, long second);
};

struct s_havok_pending_island_pair;

class c_havok_island_membership
{
public:
	void havok_island_queue_pair(s_havok_pending_island_pair const *pair);
};

// an object's shape: its type from its sixth slot
class c_havok_pair_dispatch_shape
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void slot_4() {}
	virtual long type() { return 0; }
};

// how an entity moves: its type from its seventh slot
class c_havok_pair_motion_type
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void slot_4() {}
	virtual void slot_5() {}
	virtual long type() { return 0; }
};

// the island an entity is in
struct s_havok_overlap_island_state
{
	char unknown0[0x24];
	long index;
	char unknown28;
	bool is_awake;
	char unknown2a[0x30 - 0x2a];
	bool can_add_pairs_directly;
};

struct s_havok_overlap_pair_entity
{
	char unknown0[0x3c];
	c_havok_pair_motion_type *motion;
	bool fixed;
	char unknown41[0x44 - 0x41];
	s_havok_overlap_island_state *island;
	signed char type;
};

struct s_havok_overlap_shape_link
{
	c_havok_pair_dispatch_shape *shape;
	char unknown4[0x10 - 4];
};

// the part of an object the pair list holds: its id
struct s_havok_overlap_sort_key
{
	long field_0;
	unsigned long id;
	char unknown8[0x10 - 8];
};

struct s_havok_overlap_collidable : s_havok_overlap_shape_link, s_havok_overlap_sort_key
{
	s_havok_overlap_pair_entity *entity;
};

// what the agent's creator hands the agent's constructor, given back when no
// agent is made
class c_havok_pair_contact_manager
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void release() {}
};

class c_havok_pair_manager_factory
{
public:
	virtual void slot_0() {}
	virtual c_havok_pair_contact_manager *create(s_havok_overlap_collidable *a, s_havok_overlap_collidable *b, void *dispatcher) { return 0; }
};

struct s_havok_overlap_agent
{
	char unknown0[8];
	long contact_manager;
};

typedef s_havok_overlap_agent *(__cdecl *t_havok_agent_constructor)(s_havok_overlap_collidable *a, s_havok_overlap_collidable *b, void *dispatcher, c_havok_pair_contact_manager *info);

// the dispatcher's tables: creators by the two entities' types, and agent
// constructors by the two shapes' types
struct s_havok_pair_dispatch_tables
{
	char unknown0[0xc];
	c_havok_pair_manager_factory *creators[12][8];
	t_havok_agent_constructor handlers[32][32];
};

struct s_havok_pair_dispatcher
{
	s_havok_pair_dispatch_tables *tables;
};

// tells whether two objects collide
class c_havok_overlap_pair_filter
{
public:
	virtual void slot_0() {}
	virtual hkBool collides(s_havok_overlap_collidable *a, s_havok_overlap_collidable *b) { return hkBool(); }
};

struct s_havok_pair_filter_world
{
	char unknown0[0x250];
	c_havok_overlap_pair_filter *filter;
};

struct s_havok_overlap_key_pair
{
	s_havok_overlap_sort_key *a;
	s_havok_overlap_sort_key *b;
};

// a pair in the list: the two objects, the agent, and whether it collides
struct s_havok_sorted_pair_record
{
	s_havok_overlap_sort_key *a;
	s_havok_overlap_sort_key *b;
	s_havok_overlap_agent *agent;
	long collides;
};

// whether a pair sorts before another by its objects' ids
inline bool havok_overlap_is_before_insertion(s_havok_sorted_pair_record const *record, s_havok_overlap_key_pair const *pair)
{
	if (pair->a->id > record->a->id)
	{
		return true;
	}
	if (record->a->id != pair->a->id)
	{
		return false;
	}
	return record->b->id < pair->b->id;
}

// whether a pair in the list holds the same two objects
inline bool havok_overlap_has_same_objects(s_havok_sorted_pair_record const *record, s_havok_overlap_key_pair const *pair)
{
	return record->a->id == pair->a->id && record->b->id == pair->b->id;
}

// copies a pair of the list
inline void havok_overlap_record_copy(s_havok_sorted_pair_record &to, s_havok_sorted_pair_record const &from)
{
	to = from;
}

inline t_havok_agent_constructor havok_dispatcher_get_agent_constructor(s_havok_pair_dispatch_tables const *tables, long first, long second)
{
	return tables->handlers[first][second];
}

class c_havok_overlap_pair_merger
{
public:
	long field_0;
	s_havok_pair_filter_world *world;
	char unknown8[0x50 - 8];
	long skip_existing;
	char unknown54[0x7c - 0x54];
	s_havok_pair_dispatcher *dispatcher;
	s_havok_sorted_pair_record *cursor;
	s_havok_sorted_pair_record *end;
	s_havok_sorted_pair_record *out;

	void havok_island_add_pair(s_havok_overlap_key_pair const *pair);
};

// The remaining byte differences are the two first-handle loads in the
// duplicate check. Capture the selected callback before passing its arguments.
// @retail 0x316dd0
void c_havok_overlap_pair_merger::havok_island_add_pair(s_havok_overlap_key_pair const *pair)
{
	while (cursor < end && havok_overlap_is_before_insertion(cursor, pair))
	{
		havok_overlap_record_copy(*out, *cursor);
		out++;
		cursor++;
	}
	if (skip_existing != 0 && cursor != end && havok_overlap_has_same_objects(cursor, pair))
	{
		return;
	}
	s_havok_sorted_pair_record *record = out;
	s_havok_overlap_collidable *a = static_cast<s_havok_overlap_collidable *>(pair->a);
	s_havok_overlap_collidable *b = static_cast<s_havok_overlap_collidable *>(pair->b);
	record->a = a;
	record->b = b;
	s_havok_overlap_pair_entity *first = a->entity;
	s_havok_overlap_pair_entity *second = b->entity;
	if (first->island != second->island)
	{
		s_havok_overlap_island_state *const fixed_island = (s_havok_overlap_island_state *)((char *)this - 0x1c);
		// the island that is not the fixed one, which holds this object
		s_havok_overlap_island_state *island = first->island == fixed_island ? second->island : first->island;
		if (island->index != -1 && !island->is_awake)
		{
			((hkWorld *)world)->havok_world_activate_island((c_havok_body_group *)island);
		}
		if (!island->can_add_pairs_directly)
		{
			((c_havok_island_membership *)island)->havok_island_queue_pair((s_havok_pending_island_pair const *)pair);
			return;
		}
		if (!first->fixed && !second->fixed)
		{
			((c_havok_island_merge_queue *)world)->havok_world_queue_island_merge((long)first, (long)second);
		}
	}
	c_havok_pair_contact_manager *info = dispatcher->tables->creators[first->type][second->type]->create(a, b, dispatcher);
	s_havok_pair_dispatcher *dispatch = dispatcher;
	s_havok_pair_dispatch_tables *tables = dispatch->tables;
	long const first_shape = a->shape->type();
	long const second_shape = b->shape->type();
	s_havok_overlap_agent *agent = havok_dispatcher_get_agent_constructor(tables, first_shape, second_shape)(a, b, dispatch, info);
	record->agent = agent;
	if (agent != 0 && agent->contact_manager != 0)
	{
		s_havok_overlap_pair_entity *first_entity = a->entity;
		s_havok_overlap_pair_entity *second_entity = b->entity;
		if ((first_entity->motion->type() == 6 || first_entity->fixed) &&
			(second_entity->motion->type() == 6 || second_entity->fixed))
		{
			record->collides = -1;
		}
		else
		{
			record->collides = (world->filter->collides(a, b).m_bool != 0) - 1;
		}
	}
	else
	{
		record->agent = 0;
		info->release();
	}
	out++;
}
