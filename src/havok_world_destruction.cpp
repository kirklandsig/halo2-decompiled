// @flags /O2 /GL- /GX
// Takes the physics world down. The world removes its query volumes and bodies through the usual removal paths,
// so their listeners receive events during shutdown. It then releases the collision system and its settings.
// A query volume tracks the bodies that overlap a box or shape. An island is a group of bodies simulated together.
// c_havok_world, hkWorld, c_havok_island_merger, c_contact_query_world and s_havok_contact_event_world are all one
// object, the physics world. Each declares the part that one group of functions uses.
#include "havok_components.h"
#include "havok_world.h"
#include "havok_island_membership.h"
#include "havok_constraint_entities.h"
#include "havok_growable_array.h"
#include "havok_reference.h"
#include "havok_world_contact_events.h"
#include "havok_world_object_dispatch.h"
#include "havok_pair_dispatch.h"

// Releases one reference and destroys the object when its count reaches zero.
// Objects in the map's tag data keep one reference when their last owner releases them.
// k_havok_destroy_free_storage_flag makes destroy free the object's storage too.
inline void havok_world_release_reference(c_havok_referenced_object *counted)
{
	counted->reference_count--;
	if (counted->reference_count == 0)
	{
		if (havok_object_is_cache_resident((long)counted))
		{
			counted->reference_count = 1;
		}
		else
		{
			((c_havok_world_resource_destructor *)counted)->destroy(k_havok_destroy_free_storage_flag);
		}
	}
}

// Removes the world's query volumes and bodies, notifies destruction listeners and releases
// the collision system and its settings. Pending island merges refer to bodies by pointer,
// so they must finish before any body leaves. Unlocking the world lets each removal run immediately.
// @retail 0x310a70
c_havok_world::~c_havok_world()
{
	if (pending_island_merges.size > 0)
	{
		((c_havok_island_merger *)this)->havok_world_flush_island_merges();
	}
	locked = false;

	// Each removal can move another volume or island into slot zero.
	while (volumes.size > 0)
	{
		((c_contact_query_world *)this)->remove(volumes.data[0]);
	}
	while (active_islands.size > 0)
	{
		((hkWorld *)this)->entity_world_remove(active_islands.data[0]->m_entities[0]);
	}
	while (inactive_islands.size > 0)
	{
		((hkWorld *)this)->entity_world_remove(inactive_islands.data[0]->m_entities[0]);
	}

	// Each queued removal holds a separate reference to its body.
	if (pending_entity_removals.size != 0)
	{
		for (int i = 0; i < pending_entity_removals.size; i++)
		{
			havok_world_release_reference(pending_entity_removals.data[i]);
		}
		pending_entity_removals.size = 0;
	}
	// The fixed island belongs to neither list. Its anchor body has both the reference
	// taken on insertion and the one retained by the world at construction.
	((hkWorld *)this)->entity_world_remove(fixed_body);
	havok_world_release_reference((c_havok_referenced_object *)fixed_body);
	fixed_body = 0;
	while (fixed_island_bodies->m_entity_count > 0)
	{
		((hkWorld *)this)->entity_world_remove(fixed_island_bodies->m_entities[0]);
	}
	if (fixed_island_bodies != 0)
	{
		((c_havok_world_resource_destructor *)fixed_island_bodies)->destroy(k_havok_destroy_free_storage_flag);
	}
	fixed_island_bodies = 0;

	// The world normally closes gaps in each queued entity's listener, constraint and action lists
	// at the end of integration. The queue holds a reference to each entity until then.
	for (int i = 0; i < pending_compactions.size; i++)
	{
		((c_havok_entity_list_compactor *)pending_compactions.data[i])->havok_entity_compact_reference_lists();
		havok_world_release_reference(pending_compactions.data[i]);
	}
	pending_compactions.size = 0;

	// Destruction listeners see an empty world with its broad phase, dispatcher and filters still intact.
	havok_world_notify_destruction((s_havok_contact_event_world *)this);
	havok_world_release_reference(broadphase_reference);
	broadphase_reference = 0;
	havok_world_release_reference(dispatcher_reference);
	dispatcher_reference = 0;
	havok_world_release_reference(pair_filter_reference);
	delete pair_dispatch_table;
	if (volume_pair_listener_destructor != 0)
	{
		volume_pair_listener_destructor->destroy(k_havok_destroy_free_storage_flag);
	}
	havok_world_release_reference(collision_filter_reference);
	void *step_settings = collision_input->block;
	g_havok_block_allocator->release_block(step_settings, k_havok_collision_step_settings_bytes, k_havok_world_query_tag);
	s_havok_world_query_settings *query_settings = collision_input;
	g_havok_block_allocator->release_block(
		query_settings, (long)sizeof(s_havok_world_query_settings), k_havok_world_query_tag);
	if (contact_threshold_listener_destructor != 0)
	{
		contact_threshold_listener_destructor->destroy(k_havok_destroy_free_storage_flag);
	}
}
