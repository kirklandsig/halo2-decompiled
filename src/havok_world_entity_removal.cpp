// @flags /O2 /GL-
// Havok (third-party physics library): removing an entity from the world.
// While the world is locked the entity waits in a list (with a reference)
// and the result is no; otherwise the pending operations run first, the
// entity leaves the world's lists, its listeners and the world's are told,
// and the world lets go of it.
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

// the world as the functions this one calls see it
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

// the world's fields this function reads
struct s_havok_world_removal_state
{
	char unknown0[0x24];
	long pending_count;
	char unknown28[0xf0 - 0x28];
	s_havok_entity_removal_queue waiting;
	char unknownfc[0x12c - 0xfc];
	unsigned char locked;
};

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
			// the deleting destructor, first in the vtable, without the null
			// test `delete` adds
			((c_havok_entity_disposer *)counted)->destroy(1);
		}
	}
	result.m_bool = true;
	return result;
}
