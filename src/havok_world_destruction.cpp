// @flags /O2 /GL- /GX
// The Havok world removes query volumes and bodies through the usual removal paths so their
// listeners receive events during shutdown. It then releases the collision system and its settings.
#include "havok_components.h"
#include "havok_world.h"
#include "havok_growable_array.h"

bool __cdecl havok_object_is_cache_resident(long value);

struct s_havok_contact_event_world;
void __cdecl havok_world_notify_destruction(s_havok_contact_event_world *world);

class c_havok_island_merger
{
public:
	void havok_world_flush_island_merges();
};

class c_havok_entity_list_compactor
{
public:
	void havok_entity_compact_reference_lists();
};

class c_contact_query_world
{
public:
	void *add(void *volume);
	void remove(void *volume);
};

// Objects in the map's tag data keep one reference when their last owner releases them.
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
			((c_havok_world_resource_destructor *)counted)->destroy(1);
		}
	}
}

#include "havok_pair_dispatch.h"

// Pending island merges refer to bodies by pointer, so they must finish before any body leaves.
// Unlocking the world lets each removal run immediately.
// @retail 0x310a70
c_havok_world::~c_havok_world()
{
	if (pending.size > 0)
	{
		((c_havok_island_merger *)this)->havok_world_flush_island_merges();
	}
	locked = false;
	while (volumes.size > 0)
	{
		((c_contact_query_world *)this)->remove(volumes.data[0]);
	}
	while (active_groups.size > 0)
	{
		((hkWorld *)this)->entity_world_remove(active_groups.data[0]->m_entities[0]);
	}
	while (inactive_groups.size > 0)
	{
		((hkWorld *)this)->entity_world_remove(inactive_groups.data[0]->m_entities[0]);
	}
	// Each queued removal holds a separate reference to its body.
	if (waiting.size != 0)
	{
		for (int i = 0; i < waiting.size; i++)
		{
			havok_world_release_reference(waiting.data[i]);
		}
		waiting.size = 0;
	}
	// The fixed island belongs to neither list and survives the removal of its last body.
	((hkWorld *)this)->entity_world_remove(fixed_body);
	havok_world_release_reference((c_havok_referenced_object *)fixed_body);
	fixed_body = 0;
	while (fixed_group->m_entity_count > 0)
	{
		((hkWorld *)this)->entity_world_remove(fixed_group->m_entities[0]);
	}
	if (fixed_group != 0)
	{
		((c_havok_world_resource_destructor *)fixed_group)->destroy(1);
	}
	fixed_group = 0;
	// The world normally compacts these entities' lists at the end of integration.
	for (int i = 0; i < released.size; i++)
	{
		((c_havok_entity_list_compactor *)released.data[i])->havok_entity_compact_reference_lists();
		havok_world_release_reference(released.data[i]);
	}
	released.size = 0;
	// Destruction listeners see an empty world with its broad phase, dispatcher and filters still intact.
	havok_world_notify_destruction((s_havok_contact_event_world *)this);
	havok_world_release_reference(axis_sweep_reference);
	axis_sweep_reference = 0;
	havok_world_release_reference(dispatcher_reference);
	dispatcher_reference = 0;
	havok_world_release_reference(pair_filter_reference);
	delete helper;
	if (owned_13c != 0)
	{
		owned_13c->destroy(1);
	}
	havok_world_release_reference(collision_filter_reference);
	void *settings_block = settings->block;
	g_havok_block_allocator->release_block(settings_block, 0x20, 0x1a);
	s_havok_world_query_settings *settings_itself = settings;
	g_havok_block_allocator->release_block(settings_itself, 0x10, 0x1a);
	if (owned_254 != 0)
	{
		owned_254->destroy(1);
	}
}
