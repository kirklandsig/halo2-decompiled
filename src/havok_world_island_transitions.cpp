// @flags /O2 /GL-
// Havok (third-party physics library): a world's lists: moving an island
// between the active and inactive lists, keeping each island's index in its
// list, adding referenced entries to the pending lists, and flushing the
// pending lists, dropping their references.
#include "havok_growable_array.h"
#include "world_pair_filter.h"

class hkBool
{
public:
	hkBool() {}

	char m_bool;
};

struct s_havok_activation_event_world;
struct s_havok_activation_event_island;
void __cdecl havok_island_notify_activation(s_havok_activation_event_world *world, s_havok_activation_event_island *group);
void __cdecl havok_island_notify_deactivation(s_havok_activation_event_world *world, s_havok_activation_event_island *group);
bool __cdecl havok_object_is_cache_resident(long value);

class c_havok_queued_world_reference
{
public:
	virtual void destroy(unsigned int flags) = 0;
};

// drops a reference, deleting the object with the last one; objects that
// came with the cache file are never deleted, their count goes back to 1
static __forceinline void havok_world_release_queued_reference(void *pointer)
{
	c_havok_referenced_object *object = (c_havok_referenced_object *)pointer;
	object->reference_count--;
	if (object->reference_count == 0)
	{
		if (havok_object_is_cache_resident((long)object))
		{
			object->reference_count = 1;
		}
		else
		{
			// the deleting destructor, first in the vtable, without the null
			// test `delete` adds
			((c_havok_queued_world_reference *)object)->destroy(1);
		}
	}
}

class c_havok_body_group
{
public:
	char unknown0[0x24];
	long index;
	char unknown28;
	bool active;
	char unknown2a[0x30 - 0x2a];
	bool can_add_pairs_directly;
	char unknown31[0x34 - 0x31];
	long short_deactivation_time;
	long long_deactivation_time;
};

ELEMENTS_2D91D0(s_havok_simulation_island_list, c_havok_body_group *);
ELEMENTS_2D91D0(s_havok_pending_world_objects, void *);

struct s_havok_deactivation_request_body
{
	unsigned short unknown0[3];
	unsigned short reference_count;
	char unknown8[0x44 - 8];
	c_havok_body_group *island;
};

class hkWorld
{
public:
	char unknown0[8];
	s_havok_simulation_island_list active_islands;
	s_havok_simulation_island_list inactive_islands;
	char unknown20[0x108 - 0x20];
	s_havok_pending_world_objects pending_islands;
	s_havok_pending_world_objects pending_entity_compactions;

	void havok_world_queue_body_deactivation(void *pending);
	void world_island_discard(c_havok_body_group *island);
	void havok_world_activate_island(c_havok_body_group *island);
	void havok_world_queue_entity_compaction(void *pending);
	void havok_world_flush_deactivation_requests();
};

// Retains the body and queues a request to deactivate its island.
// @retail 0x30cc20
void hkWorld::havok_world_queue_body_deactivation(void *pending)
{
	pending_islands.append(pending);
	((c_havok_referenced_object *)pending)->reference_count++;
}

// @retail 0x30cc60
void hkWorld::world_island_discard(c_havok_body_group *island)
{
	inactive_islands.append(island);
	active_islands.data[island->index] = active_islands.data[active_islands.size - 1];
	active_islands.data[island->index]->index = island->index;
	active_islands.size--;
	long &index = island->index;
	index = inactive_islands.size - 1;
	island->active = false;
	havok_island_notify_deactivation((s_havok_activation_event_world *)this, (s_havok_activation_event_island *)island);
}

// Moves an island to the active list, resets its timers and notifies world and body listeners.
// @retail 0x30ccd0
void hkWorld::havok_world_activate_island(c_havok_body_group *island)
{
	active_islands.append(island);
	inactive_islands.data[island->index] = inactive_islands.data[inactive_islands.size - 1];
	inactive_islands.data[island->index]->index = island->index;
	long &size = inactive_islands.size;
	--size;
	long &index = island->index;
	index = active_islands.size - 1;
	bool &active = island->active;
	active = true;
	island->short_deactivation_time = 0;
	island->long_deactivation_time = 0;
	havok_island_notify_activation((s_havok_activation_event_world *)this, (s_havok_activation_event_island *)island);
	island->can_add_pairs_directly = false;
}

// Retains the entity until the world can compact its listener, constraint and action lists.
// @retail 0x30cd50
void hkWorld::havok_world_queue_entity_compaction(void *pending)
{
	((c_havok_referenced_object *)pending)->reference_count++;
	pending_entity_compactions.append(pending);
}

struct s_havok_queued_constraint_body
{
	char unknown0[0x44];
	void *handler;
};

struct s_havok_queued_constraint
{
	char unknown0[0xc];
	s_havok_queued_constraint_body *owner;
};

class c_havok_component_removal_view
{
public:
	char unknown0[0xfc];
	s_havok_pending_world_objects collected;

	hkBool havok_world_remove_constraint(void *arg_0);
	void havok_world_flush_constraint_removals();
};

// Removes queued constraints whose first body still has an island and releases all queued references.
// @retail 0x30cda0
void c_havok_component_removal_view::havok_world_flush_constraint_removals()
{
	for (long i = 0; i < collected.size; i++)
	{
		s_havok_queued_constraint *contact = (s_havok_queued_constraint *)collected.data[i];
		if (contact->owner->handler != 0)
		{
			havok_world_remove_constraint(contact);
		}
		havok_world_release_queued_reference(collected.data[i]);
	}
	collected.size = 0;
}

// Deactivates any active islands named by the queued bodies and releases the body references.
// @retail 0x30ce20
void hkWorld::havok_world_flush_deactivation_requests()
{
	for (long i = 0; i < pending_islands.size; i++)
	{
		c_havok_body_group *island = ((s_havok_deactivation_request_body *)pending_islands.data[i])->island;
		if (island != 0 && island->active)
		{
			world_island_discard(island);
		}
		havok_world_release_queued_reference(pending_islands.data[i]);
	}
	pending_islands.size = 0;
}

// Holds the Boolean result of the pair motion test.
// @retail 0x30cea0 deleting c_havok_world_pair_filter

struct s_havok_pair_filter_result
{
	unsigned char value;
	s_havok_pair_filter_result(unsigned char v) : value(v) {}
};

class c_havok_pair_motion_filter
{
public:
	s_havok_pair_filter_result havok_pair_has_immovable_body(s_havok_pair_filter_collidable const *a, s_havok_pair_filter_collidable const *b) const;
};

s_havok_pair_filter_result c_havok_world_pair_filter::query_pair(s_havok_pair_filter_collidable const *a, s_havok_pair_filter_collidable const *b) const
{
	return ((c_havok_pair_motion_filter const *)this)->havok_pair_has_immovable_body(a, b);
}
