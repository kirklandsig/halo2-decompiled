// @flags /O2 /GL-
// Removing an entity ends its broad phase overlaps before the world and entity listeners run.
// The entity still belongs to its simulation island during those callbacks.
#include "havok_components.h"
#include "havok_growable_array.h"
#include "havok_event_listeners.h"
#include "havok_entity_lifetime_events.h"

bool __cdecl havok_object_is_cache_resident(long value);
void __cdecl havok_world_notify_entity_removed(s_havok_event_listener_groups *world, void *event);

class c_havok_indexed_island_entity;

class c_havok_entity_disposer
{
public:
	virtual void destroy(unsigned int flags) = 0;
};

class c_havok_island_merger
{
public:
	void havok_world_flush_island_merges();
};

class c_havok_entity_remover
{
public:
	void havok_broadphase_remove_entity(c_havok_indexed_island_entity *entity);
};

class c_havok_island_entity_remover
{
public:
	void havok_entity_detach_from_island(c_havok_indexed_island_entity *entity);
};

ELEMENTS_2D91D0(s_havok_entity_removal_queue, hkEntity *);

struct s_havok_world_removal_state
{
	char unknown0[0x24];
	long pending_count;
	char unknown28[0xf0 - 0x28];
	s_havok_entity_removal_queue waiting;
	char unknownfc[0x12c - 0xfc];
	unsigned char locked;
};

// A locked world retains the entity for later removal and returns false. Otherwise it completes
// pending island merges before removing the entity and releasing its reference.
// @retail 0x30f800
hkBool hkWorld::entity_world_remove(hkEntity *entity)
{
	s_havok_world_removal_state *world = (s_havok_world_removal_state *)this;
	c_havok_referenced_object *counted = (c_havok_referenced_object *)entity;
	hkBool result;
	if (world->locked == 1)
	{
		world->waiting.append(entity);
		counted->reference_count++;
		result.m_bool = false;
		return result;
	}
	if (world->pending_count > 0)
	{
		((c_havok_island_merger *)this)->havok_world_flush_island_merges();
	}
	((c_havok_entity_remover *)this)->havok_broadphase_remove_entity((c_havok_indexed_island_entity *)entity);
	havok_world_notify_entity_removed((s_havok_event_listener_groups *)this, entity);
	havok_entity_notify_removed((c_havok_entity_listener_view *)entity);
	((c_havok_island_entity_remover *)this)->havok_entity_detach_from_island((c_havok_indexed_island_entity *)entity);
	counted->reference_count--;
	if (counted->reference_count == 0)
	{
		if (havok_object_is_cache_resident((long)counted))
		{
			counted->reference_count = 1;
		}
		else
		{
			// Calling slot 0 skips the null check in delete to match the original's code.
			((c_havok_entity_disposer *)counted)->destroy(1);
		}
	}
	result.m_bool = true;
	return result;
}
