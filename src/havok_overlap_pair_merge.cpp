// @flags /O2 /GL-
// The physics world merges new overlaps into a list sorted by both object IDs. Each new pair can
// wake an island, queue an island merge and acquire a collision agent.

#include "havok_boolean.h"
#include "havok_motion_kinds.h"

enum
{
	k_havok_response_type_count = 8,
	k_havok_shape_type_count = 32,
	k_invalid_island_index = -1,
	k_first_contact_search_disabled = -1
};

#define k_island_merger_offset 0x1c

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
	virtual c_havok_pair_contact_manager *create(s_havok_overlap_collidable *first, s_havok_overlap_collidable *second, void *dispatcher) { return 0; }
};

struct s_havok_overlap_agent
{
	char unknown0[8];
	long contact_manager;
};

typedef s_havok_overlap_agent *(__cdecl *t_havok_agent_constructor)(s_havok_overlap_collidable *first, s_havok_overlap_collidable *second, void *dispatcher, c_havok_pair_contact_manager *contact_manager);

// The collision response types select the contact manager factory. The shape types select the agent constructor.
struct s_havok_pair_dispatch_tables
{
	char unknown0[0xc];
	// The first 8 rows hold the 8x8 response-type factories; the remaining 4 rows span the 32-word type mask before handlers.
	c_havok_pair_manager_factory *creators[12][k_havok_response_type_count];
	t_havok_agent_constructor handlers[k_havok_shape_type_count][k_havok_shape_type_count];
};

struct s_havok_pair_dispatcher
{
	s_havok_pair_dispatch_tables *tables;
};

class c_havok_overlap_pair_filter
{
public:
	virtual void slot_0() {}
	virtual hkBool collides(s_havok_overlap_collidable *first, s_havok_overlap_collidable *second) { return hkBool(); }
};

struct s_havok_pair_filter_world
{
	char unknown0[0x250];
	c_havok_overlap_pair_filter *filter;
};

struct s_havok_overlap_key_pair
{
	s_havok_overlap_sort_key *first;
	s_havok_overlap_sort_key *second;
};

// The merge reads the sort keys of the endpoints in s_havok_island_agent_entry.
struct s_havok_sorted_pair_record
{
	s_havok_overlap_sort_key *first;
	s_havok_overlap_sort_key *second;
	s_havok_overlap_agent *agent;
	long search_step;
};

inline bool havok_overlap_is_before_insertion(s_havok_sorted_pair_record const *record, s_havok_overlap_key_pair const *pair)
{
	if (pair->first->id > record->first->id)
	{
		return true;
	}
	if (record->first->id != pair->first->id)
	{
		return false;
	}
	return record->second->id < pair->second->id;
}

inline bool havok_overlap_has_same_objects(s_havok_sorted_pair_record const *record, s_havok_overlap_key_pair const *pair)
{
	return record->first->id == pair->first->id && record->second->id == pair->second->id;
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

// Merge into a temporary array in order of the two IDs. Leave a matching record at the cursor
// so a later callback or the caller's final copy preserves its agent.
// @retail 0x316dd0
void c_havok_overlap_pair_merger::havok_island_add_pair(s_havok_overlap_key_pair const *pair)
{
	// skip_existing is the old record count. An empty list needs no duplicate check.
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

	// Recover the enclosing collidables for dispatch. The record itself stores their sort keys.
	s_havok_sorted_pair_record *record = out;
	s_havok_overlap_collidable *first_collidable = static_cast<s_havok_overlap_collidable *>(pair->first);
	s_havok_overlap_collidable *second_collidable = static_cast<s_havok_overlap_collidable *>(pair->second);
	record->first = first_collidable;
	record->second = second_collidable;
	s_havok_overlap_pair_entity *first = first_collidable->entity;
	s_havok_overlap_pair_entity *second = second_collidable->entity;

	// The listener starts 0x1c bytes into the current island. Check whether the other island
	// can accept pairs directly.
	if (first->island != second->island)
	{
		s_havok_overlap_island_state *const current_island = (s_havok_overlap_island_state *)((char *)this - k_island_merger_offset);
		s_havok_overlap_island_state *island = first->island == current_island ? second->island : first->island;
		if (island->index != k_invalid_island_index && !island->is_awake)
		{
			((hkWorld *)world)->havok_world_activate_island((c_havok_body_group *)island);
		}
		// Waking an island clears can_add_pairs_directly. Its next sweep takes the queued pair.
		// Returning before out advances leaves this slot available for the next insertion.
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

	// Create the contact manager and collision agent for the pair from the dispatch tables.
	c_havok_pair_contact_manager *contact_manager = dispatcher->tables->creators[first->type][second->type]->create(
		first_collidable, second_collidable, dispatcher);
	s_havok_pair_dispatcher *dispatch = dispatcher;
	s_havok_pair_dispatch_tables *tables = dispatch->tables;
	long const first_shape = first_collidable->shape->type();
	long const second_shape = second_collidable->shape->type();
	s_havok_overlap_agent *agent = havok_dispatcher_get_agent_constructor(tables, first_shape, second_shape)(
		first_collidable, second_collidable, dispatch, contact_manager);
	record->agent = agent;

	// search_step holds the initial step of the first-contact time search.
	// Zero starts at the base tolerance. -1 disables the search but still allows contact processing.
	if (agent != 0 && agent->contact_manager != 0)
	{
		s_havok_overlap_pair_entity *first_entity = first_collidable->entity;
		s_havok_overlap_pair_entity *second_entity = second_collidable->entity;
		if ((first_entity->motion->type() == _havok_motion_kind_keyframed || first_entity->fixed) &&
			(second_entity->motion->type() == _havok_motion_kind_keyframed || second_entity->fixed))
		{
			record->search_step = k_first_contact_search_disabled;
		}
		else
		{
			record->search_step = (world->filter->collides(first_collidable, second_collidable).m_bool != 0) - 1;
		}
	}
	else
	{
		record->agent = 0;
		// Release the manager if no agent takes ownership of it.
		contact_manager->release();
	}
	out++;
}
