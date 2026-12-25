// @flags /O2 /GL-
// The physics world merges new overlaps into a list sorted by both object IDs. Each new pair can
// wake an island, queue an island merge and acquire a collision agent.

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

// The pair list points to the sort key inside each collidable object.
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

// The entity types select the contact manager factory. The shape types select the agent constructor.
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

struct s_havok_sorted_pair_record
{
	s_havok_overlap_sort_key *a;
	s_havok_overlap_sort_key *b;
	s_havok_overlap_agent *agent;
	long collision_rejected_mask;
};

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

inline bool havok_overlap_has_same_objects(s_havok_sorted_pair_record const *record, s_havok_overlap_key_pair const *pair)
{
	return record->a->id == pair->a->id && record->b->id == pair->b->id;
}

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

// Existing pairs with smaller IDs pass through unchanged. When duplicates are skipped, the cursor
// stays on the matching record so a later copy preserves its agent.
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
		s_havok_overlap_island_state *const current_island = (s_havok_overlap_island_state *)((char *)this - 0x1c);
		// The merger sits at offset 0x1c in the current island. Choose the first body's island
		// unless it is the current one, in which case choose the second body's island.
		s_havok_overlap_island_state *island = first->island == current_island ? second->island : first->island;
		if (island->index != -1 && !island->is_awake)
		{
			((hkWorld *)world)->havok_world_activate_island((c_havok_body_group *)island);
		}
		// A queued pair leaves the output slot available for the next insertion.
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
		// The collision field is zero for an accepted pair and -1 for a rejected pair.
		if ((first_entity->motion->type() == 6 || first_entity->fixed) &&
			(second_entity->motion->type() == 6 || second_entity->fixed))
		{
			record->collision_rejected_mask = -1;
		}
		else
		{
			record->collision_rejected_mask = (world->filter->collides(a, b).m_bool != 0) - 1;
		}
	}
	else
	{
		record->agent = 0;
		// Release the manager if no agent takes ownership of it.
		info->release();
	}
	out++;
}
