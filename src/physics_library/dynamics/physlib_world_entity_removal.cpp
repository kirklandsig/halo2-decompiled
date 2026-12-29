// @flags /O2 /GL-
// Takes an entity, an object such as a rigid body, out of the physics world. Its broad phase overlaps, the record of
// what its bounds touch, end before the world and entity listeners run. The entity still belongs to its simulation
// island, the group of bodies that are simulated together, during those callbacks.
// The casts of `this` reach other views of the same world. Each declares the part that one group of functions uses.
#include "physlib_components.h"
#include "physlib_growable_array.h"
#include "physlib_event_listeners.h"
#include "physlib_entity_lifetime_events.h"
#include "physlib_reference.h"
#include "physlib_world_membership_events.h"
#include "physlib_island_membership.h"
#include "physlib_entity_reinsertion.h"

// An object with its deleting destructor in slot 0. k_physlib_destroy_free_storage_flag makes destroy free the memory
// too.
class c_physlib_entity_disposer
{
public:
	virtual void destroy(unsigned int flags) = 0;
};

PHYSLIB_GROWABLE_ARRAY(s_physlib_entity_removal_queue, c_physlib_entity_view *);

// The fields of c_physlib_game_world that a removal reads.
struct s_physlib_world_removal_state
{
	char unknown0[0x24];
	long pending_merge_count; // Pairs of entities whose islands the world may need to join.
	char unknown28[0xf0 - 0x28];
	s_physlib_entity_removal_queue pending_removals;
	char unknownfc[0x12c - 0xfc];
	unsigned char locked;
};

// Removes the entity from the world, releases the world's reference to it and returns true. Pending island merges are
// completed first. A world that is locked in the middle of its work keeps the entity in a list for later removal and
// returns false.
// @retail 0x30f800
c_physlib_boolean c_physlib_game_world::entity_world_remove(c_physlib_entity_view *entity)
{
	s_physlib_world_removal_state *world = (s_physlib_world_removal_state *)this;
	c_physlib_entity_view *counted = entity; // The separate pointer keeps the original reference release sequence.
	c_physlib_boolean result;
	if (world->locked == 1)
	{
		world->pending_removals.append(entity);
		entity->reference_count++;
		result.m_bool = false;
		return result;
	}
	if (world->pending_merge_count > 0)
	{
		((c_physlib_island_merger *)this)->physlib_world_flush_island_merges();
	}
	((c_physlib_entity_remover *)this)->physlib_broadphase_remove_entity((c_physlib_indexed_island_entity *)entity);
	physlib_world_notify_entity_removed((s_physlib_event_listener_groups *)this, entity);
	physlib_entity_notify_removed((c_physlib_entity_listener_view *)entity);
	((c_physlib_world_island_membership *)this)->physlib_entity_detach_from_island((c_physlib_indexed_island_entity *)entity);
	entity->reference_count--;
	if (entity->reference_count == 0)
	{
		if (physlib_object_is_cache_resident((long)counted))
		{
			entity->reference_count = 1;
		}
		else
		{
			// Slot 0 runs the deleting destructor without a null check to match the original's code.
			((c_physlib_entity_disposer *)counted)->destroy(k_physlib_destroy_free_storage_flag);
		}
	}
	result.m_bool = true;
	return result;
}
