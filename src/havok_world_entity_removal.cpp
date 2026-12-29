// @flags /O2 /GL-
// Takes an entity, an object such as a rigid body, out of the physics world. Its broad phase overlaps, the record of
// what its bounds touch, end before the world and entity listeners run. The entity still belongs to its simulation
// island, the group of bodies that are simulated together, during those callbacks.
// The casts of `this` reach other views of the same world. Each declares the part that one group of functions uses.
#include "havok_components.h"
#include "havok_growable_array.h"
#include "havok_event_listeners.h"
#include "havok_entity_lifetime_events.h"
#include "havok_reference.h"
#include "havok_world_membership_events.h"
#include "havok_island_membership.h"
#include "havok_entity_reinsertion.h"

// Any object with a virtual destructor. k_havok_destroy_free_storage_flag makes destroy free the memory too.
class c_havok_entity_disposer
{
public:
	virtual void destroy(unsigned int flags) = 0;
};

HAVOK_GROWABLE_ARRAY(s_havok_entity_removal_queue, hkEntity *);

// The fields of hkWorld that a removal reads.
struct s_havok_world_removal_state
{
	char unknown0[0x24];
	long pending_merge_count; // Pairs of entities whose islands the world may need to join.
	char unknown28[0xf0 - 0x28];
	s_havok_entity_removal_queue pending_removals;
	char unknownfc[0x12c - 0xfc];
	unsigned char locked;
};

// Removes the entity from the world, releases the world's reference to it and returns true. Pending island merges are
// completed first. A world that is locked in the middle of its work keeps the entity in a list for later removal and
// returns false.
// @retail 0x30f800
hkBool hkWorld::entity_world_remove(hkEntity *entity)
{
	s_havok_world_removal_state *world = (s_havok_world_removal_state *)this;
	hkEntity *counted = entity; // The separate pointer keeps the original reference release sequence.
	hkBool result;
	if (world->locked == 1)
	{
		world->pending_removals.append(entity);
		entity->reference_count++;
		result.m_bool = false;
		return result;
	}
	if (world->pending_merge_count > 0)
	{
		((c_havok_island_merger *)this)->havok_world_flush_island_merges();
	}
	((c_havok_entity_remover *)this)->havok_broadphase_remove_entity((c_havok_indexed_island_entity *)entity);
	havok_world_notify_entity_removed((s_havok_event_listener_groups *)this, entity);
	havok_entity_notify_removed((c_havok_entity_listener_view *)entity);
	((c_havok_world_island_membership *)this)->havok_entity_detach_from_island((c_havok_indexed_island_entity *)entity);
	entity->reference_count--;
	if (entity->reference_count == 0)
	{
		if (havok_object_is_cache_resident((long)counted))
		{
			entity->reference_count = 1;
		}
		else
		{
			// Slot 0 runs the deleting destructor without a null check to match the original's code.
			((c_havok_entity_disposer *)counted)->destroy(k_havok_destroy_free_storage_flag);
		}
	}
	result.m_bool = true;
	return result;
}
