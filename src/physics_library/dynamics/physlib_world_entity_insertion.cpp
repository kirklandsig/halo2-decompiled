// @flags /O2 /GL-
// The physics world assigns each new entity an ID and a simulation island.
// An island is a group of bodies that wake and sleep together.
// If the entity has a shape, the broad phase finds the bounding boxes that overlap its box.

#include "physlib_world_membership_events.h"
#include "physlib_components.h"
#include "physlib_entity_reinsertion.h"

struct s_physlib_event_listener_groups;

// The entity as it enters the world: with its count of references and its ID.
#define s_physlib_entering_entity_view s_physlib_world_entity
struct s_physlib_entering_entity_view
{
	char unknown0[6];
	unsigned short reference_count;
	char unknown8[0x20 - 0x8];
	long id;
	char unknown24[0x40 - 0x24];
	bool fixed;
};
#undef s_physlib_entering_entity_view

// Fixed entity IDs count down from 0x0fffffff. Other entities and query volumes share
// the counter that starts at 1 and counts up.
struct s_physlib_world_id_counters
{
	char unknown0[0x12c];
	char locked;
	char unknown12d[0x130 - 0x12d];
	long next_id;
	long next_fixed_id;
};

// Adds the entity to the world, assigns it an ID and an island, and returns the same entity.
// The world stays locked while it updates the island and the broad phase. A locked world queues
// entity removals instead of running them. The function restores the previous lock state and takes a
// reference to the entity before notifying listeners.
// @retail 0x30f2d0
c_physlib_entity_view *c_physlib_game_world::entity_world_insert(c_physlib_entity_view *entity)
{
	s_physlib_world_id_counters *owner = (s_physlib_world_id_counters *)this;
	s_physlib_world_entity *member = (s_physlib_world_entity *)entity;
	long was_locked = owner->locked;
	owner->locked = 1;
	long id;
	if (member->fixed)
	{
		id = owner->next_fixed_id--;
	}
	else
	{
		id = owner->next_id++;
	}
	member->id = id;
	((c_physlib_entity_inserter *)this)->physlib_world_assign_entity_island(member);
	((c_physlib_entity_inserter *)this)->physlib_broadphase_insert_entity(member);
	owner->locked = (char)was_locked;
	member->reference_count++;
	physlib_world_notify_entity_inserted((s_physlib_event_listener_groups *)this, member);
	return entity;
}
