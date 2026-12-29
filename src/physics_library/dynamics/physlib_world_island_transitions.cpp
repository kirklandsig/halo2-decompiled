// @flags /O2 /GL-
// The physics world moves simulation islands between active and inactive lists. The bodies in an island
// wake and sleep together. Three queues hold requests to put a body's island to sleep, entities whose
// lists have gaps to close, and constraints to remove later in the step. Each queue holds
// a reference to every object in it until the world has dealt with it.
// The world's pair filter looks for bodies that stay fixed or follow a prescribed path (keyframed bodies).
#include "physlib_components.h"
#include "physlib_island_membership.h"
#include "physlib_growable_array.h"
#include "physlib_world_island_transitions.h"
#include "world_pair_filter.h"
#include "physlib_island_activation_events.h"
#include "physlib_reference.h"

struct s_physlib_activation_event_world;

class c_physlib_queued_world_reference
{
public:
	virtual void destroy(unsigned int flags) = 0;
};

// Releases the queue's reference and destroys the object when its count reaches zero.
// Objects in the map's tag data keep one reference when the queue releases the last one.
// k_physlib_destroy_free_storage_flag makes destroy free the object's storage too.
static __forceinline void physlib_world_release_queued_reference(void *pointer)
{
	c_physlib_referenced_object *object = (c_physlib_referenced_object *)pointer;
	object->reference_count--;
	if (object->reference_count == 0)
	{
		if (physlib_object_is_cache_resident((long)object))
		{
			object->reference_count = 1;
		}
		else
		{
			// Calling slot 0 skips the null check in delete to match the original's code.
			((c_physlib_queued_world_reference *)object)->destroy(k_physlib_destroy_free_storage_flag);
		}
	}
}

// Asks the world to put the body's island to sleep before the next integration. The queue keeps
// the body, not the island, so the request follows the body if its island changes before then.
// @retail 0x30cc20
void c_physlib_game_world::physlib_world_queue_body_deactivation(void *body)
{
	pending_deactivations.append(body);
	((c_physlib_referenced_object *)body)->reference_count++;
}

// Puts an island to sleep by moving it to the inactive list. The last active island takes its old slot
// and index before the world notifies listeners.
// @retail 0x30cc60
void c_physlib_game_world::physlib_world_deactivate_island(c_physlib_body_group *island)
{
	inactive_islands.append(island);
	active_islands.data[island->index] = active_islands.data[active_islands.size - 1];
	active_islands.data[island->index]->index = island->index;
	active_islands.size--;
	long &index = island->index;
	index = inactive_islands.size - 1;
	island->active = false;
	physlib_island_notify_deactivation((s_physlib_activation_event_world *)this,
		(s_physlib_activation_event_island *)island);
}

// Wakes an island by moving it to the active list and resets both sleep timers before world and body
// listeners run. After the callbacks it clears can_add_pairs_directly. Until this island's next broad phase
// sweep, the search for overlapping boxes, other islands must put their new pairs with it in its queue.
// @retail 0x30ccd0
void c_physlib_game_world::physlib_world_activate_island(c_physlib_body_group *island)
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
	island->strict_elapsed_seconds = 0;
	island->relaxed_elapsed_seconds = 0;
	physlib_island_notify_activation((s_physlib_activation_event_world *)this,
		(s_physlib_activation_event_island *)island);
	island->can_add_pairs_directly = false;
}

// Asks the world to close the gaps in the entity's listener, constraint and action lists. The world does
// that at the end of the step or when an entity leaves its island. The queue keeps the entity alive until then.
// @retail 0x30cd50
void c_physlib_game_world::physlib_world_queue_entity_compaction(void *entity)
{
	((c_physlib_referenced_object *)entity)->reference_count++;
	pending_compactions.append(entity);
}

struct s_physlib_queued_constraint
{
	char unknown0[0xc];
	c_physlib_entity_view *first_body;
};

// This view of c_physlib_world_constraint_removal_view in physlib_constraint_manager.h has the typed list alone.
#define c_physlib_constraint_removal_queue_view c_physlib_world_constraint_removal_view
class c_physlib_constraint_removal_queue_view
{
public:
	char unknown0[0xfc];
	s_physlib_pending_world_objects pending_constraint_removals;

	c_physlib_boolean physlib_world_remove_constraint(void *constraint);
	void physlib_world_flush_constraint_removals();
};
#undef c_physlib_constraint_removal_queue_view

// Processes queued constraint removals after entity removals. The world must be unlocked
// or removals keep rejoining the queue. If the first body has left its island, the queue
// only releases its reference to the constraint.
// @retail 0x30cda0
void c_physlib_world_constraint_removal_view::physlib_world_flush_constraint_removals()
{
	for (long i = 0; i < pending_constraint_removals.size; i++)
	{
		s_physlib_queued_constraint *constraint = (s_physlib_queued_constraint *)pending_constraint_removals.data[i];
		if (constraint->first_body->island != 0)
		{
			physlib_world_remove_constraint(constraint);
		}
		physlib_world_release_queued_reference(pending_constraint_removals.data[i]);
	}
	pending_constraint_removals.size = 0;
}

// Puts each queued body's island to sleep if it is still active. The world processes these
// requests before integration. Every request releases its reference, even if the body has left the world.
// @retail 0x30ce20
void c_physlib_game_world::physlib_world_flush_deactivation_requests()
{
	for (long i = 0; i < pending_deactivations.size; i++)
	{
		c_physlib_body_group *island =
			((c_physlib_rigid_body_view *)pending_deactivations.data[i])->m_simulation_island;
		if (island != 0 && island->active)
		{
			physlib_world_deactivate_island(island);
		}
		physlib_world_release_queued_reference(pending_deactivations.data[i]);
	}
	pending_deactivations.size = 0;
}

// @retail 0x30cea0 deleting c_physlib_world_pair_filter

// Returns true if either body is fixed or follows a prescribed path that forces cannot change.
// This second kind of motion is called keyframed motion. A true result selects the pair for
// a search for the time of first contact within the step.
s_physlib_pair_filter_result c_physlib_world_pair_filter::query_pair(
	s_physlib_pair_filter_collidable const *first, s_physlib_pair_filter_collidable const *second) const
{
	return ((c_physlib_pair_motion_filter const *)this)->physlib_pair_has_fixed_or_keyframed_body(first, second);
}

class c_physlib_pending_body_reference
{
public:
	virtual void destroy(unsigned int flags) = 0;
};

// Cancels the body's pending requests to sleep. Each cancelled request releases one reference to
// the body. The loop advances past the replacement slot, so a duplicate request moved into that slot
// can survive.
// @retail 0x30c560
void c_physlib_island_deactivation_queue::physlib_world_cancel_body_deactivation(c_physlib_referenced_object *entry)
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
				if (physlib_object_is_cache_resident((long)entry))
				{
					entry->reference_count = 1;
				}
				else
				{
					((c_physlib_pending_body_reference *)entry)->destroy(k_physlib_destroy_free_storage_flag);
				}
			}
		}
	}
}
