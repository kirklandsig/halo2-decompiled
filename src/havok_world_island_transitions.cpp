// @flags /O2 /GL-
// The physics world moves simulation islands between active and inactive lists as bodies wake
// and sleep. Its queues hold references to bodies and constraints until it can process requests.
#include "havok_boolean.h"
#include "havok_growable_array.h"
#include "havok_world_island_transitions.h"
#include "world_pair_filter.h"
#include "havok_island_activation_events.h"
#include "havok_reference.h"

struct s_havok_activation_event_world;

class c_havok_queued_world_reference
{
public:
	virtual void destroy(unsigned int flags) = 0;
};

// Objects in the map's tag data keep one reference when the queue releases the last one.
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
			// Calling slot 0 skips the null check in delete to match the original's code.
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
	// Waking clears the float bits of both timers in c_havok_simulation_island.
	long short_deactivation_time;
	long long_deactivation_time;
};

HAVOK_GROWABLE_ARRAY(s_havok_simulation_island_list, c_havok_body_group *);
HAVOK_GROWABLE_ARRAY(s_havok_pending_world_objects, void *);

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
	s_havok_pending_world_objects pending_deactivations;
	s_havok_pending_world_objects pending_compactions;

	void havok_world_queue_body_deactivation(void *pending);
	void havok_world_deactivate_island(c_havok_body_group *island);
	void havok_world_activate_island(c_havok_body_group *island);
	void havok_world_queue_entity_compaction(void *pending);
	void havok_world_flush_deactivation_requests();
};

// The queue retains the body so the request follows it if its island changes before integration.
// @retail 0x30cc20
void hkWorld::havok_world_queue_body_deactivation(void *body)
{
	pending_deactivations.append(body);
	((c_havok_referenced_object *)body)->reference_count++;
}

// A sleeping island moves to the inactive list. The last active island takes its old slot
// and index before the world notifies listeners.
// @retail 0x30cc60
void hkWorld::havok_world_deactivate_island(c_havok_body_group *island)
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

// Waking an island resets both sleep timers before world and body listeners run.
// After the callbacks, another island finding a pair with this one must queue the pair
// here until this island can accept pairs directly again.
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

// The queue keeps the entity alive until the world can compact its listener, constraint and action lists.
// @retail 0x30cd50
void hkWorld::havok_world_queue_entity_compaction(void *entity)
{
	((c_havok_referenced_object *)entity)->reference_count++;
	pending_compactions.append(entity);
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

// Flushing needs only the queue. The removal view in havok_world_listener_registration.cpp also tests the lock.
class c_havok_world_constraint_removal_view
{
public:
	char unknown0[0xfc];
	s_havok_pending_world_objects pending_constraint_removals;

	hkBool havok_world_remove_constraint(void *constraint);
	void havok_world_flush_constraint_removals();
};

// The world processes entity removals first. It must be unlocked or removals keep rejoining the queue.
// If the first body has left its island, the queue only releases its reference to the constraint.
// @retail 0x30cda0
void c_havok_world_constraint_removal_view::havok_world_flush_constraint_removals()
{
	for (long i = 0; i < pending_constraint_removals.size; i++)
	{
		s_havok_queued_constraint *constraint = (s_havok_queued_constraint *)pending_constraint_removals.data[i];
		if (constraint->owner->handler != 0)
		{
			havok_world_remove_constraint(constraint);
		}
		havok_world_release_queued_reference(pending_constraint_removals.data[i]);
	}
	pending_constraint_removals.size = 0;
}

// Before integration, the world puts each queued body's island to sleep if it is still active.
// Every request releases its reference, even if the body has left the world.
// @retail 0x30ce20
void hkWorld::havok_world_flush_deactivation_requests()
{
	for (long i = 0; i < pending_deactivations.size; i++)
	{
		c_havok_body_group *island = ((s_havok_deactivation_request_body *)pending_deactivations.data[i])->island;
		if (island != 0 && island->active)
		{
			havok_world_deactivate_island(island);
		}
		havok_world_release_queued_reference(pending_deactivations.data[i]);
	}
	pending_deactivations.size = 0;
}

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

// The filter returns true if either body is fixed or has keyframed motion.
s_havok_pair_filter_result c_havok_world_pair_filter::query_pair(
	s_havok_pair_filter_collidable const *first, s_havok_pair_filter_collidable const *second) const
{
	return ((c_havok_pair_motion_filter const *)this)->havok_pair_has_immovable_body(first, second);
}

class c_havok_pending_body_reference
{
public:
	virtual void destroy(unsigned int flags) = 0;
};

// Each cancelled request releases one reference to the body. The loop advances past the
// replacement slot, so a duplicate request moved into that slot can survive.
// @retail 0x30c560
void c_havok_island_deactivation_queue::havok_world_cancel_body_deactivation(c_havok_referenced_object *entry)
{
	for (int i = 0; i < entries.size; i++)
	{
		if (entries.data[i] == entry)
		{
			// The second search starts at the front to match the original's code. With duplicates it can find an
			// earlier slot than i.
			entries.fill_from_last(entries.index_of(entry));
			entry->reference_count--;
			if (entry->reference_count == 0)
			{
				if (havok_object_is_cache_resident((long)entry))
				{
					entry->reference_count = 1;
				}
				else
				{
					((c_havok_pending_body_reference *)entry)->destroy(1);
				}
			}
		}
	}
}
