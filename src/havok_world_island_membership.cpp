// @flags /O2 /GL- /GX
// The world groups connected entities into simulation islands. Removing an entity can empty
// its island, while adding an action can connect entities from several islands.
#include "havok_growable_array.h"
#include "havok_reference.h"
#include "havok_world_membership_events.h"

class c_havok_indexed_island_entity;
struct s_havok_owned_island_action;
struct s_havok_event_listener_groups;
class c_havok_body_group;

class c_havok_island_cleanup_target
{
public:
	virtual void destroy(unsigned int flags) = 0;
};

class c_havok_entity_island
{
public:
	char unknown0[0x24];
	long index;
	char unknown28;
	bool active;
	char unknown2a[0x40 - 0x2a];
	long entity_count;

	void havok_island_remove_entity(c_havok_indexed_island_entity *entity);
};

class c_havok_island_membership
{
public:
	void havok_island_add_action(s_havok_owned_island_action *member);
};

class hkWorld
{
public:
	void havok_world_activate_island(c_havok_body_group *island);
};

class c_havok_island_merge_queue
{
public:
	void havok_world_queue_island_merge(long first, long second);
};

class c_havok_entity_list_compactor
{
public:
	void havok_entity_compact_reference_lists();
};

// The entity stores its simulation island at offset 0x44.
struct s_havok_island_member_entity
{
	char unknown0[8];
	long world;
	char unknownc[0x44 - 0xc];
	c_havok_entity_island *island;
};

class c_havok_island_entity_remover;

// The seventh virtual function lists the entities that the action connects.
class c_havok_world_action
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void slot_4() {}
	virtual void slot_5() {}
	virtual void entities(void *list) {}

	unsigned short size_and_flags;
	unsigned short reference_count;
	long field_8;
	c_havok_island_entity_remover *world;
};

HAVOK_GROWABLE_ARRAY(s_havok_indexed_island_array, c_havok_entity_island *);
HAVOK_GROWABLE_ARRAY(s_havok_pending_entity_cleanup, void *);

// Up to four entity pointers fit in the list itself. The high bit of the capacity keeps
// the destructor from freeing this embedded storage.
struct s_havok_action_entity_list
{
	s_havok_island_member_entity **data;
	int size;
	int capacity_and_flags;
	s_havok_island_member_entity *embedded[4];

	s_havok_action_entity_list()
	{
		data = embedded;
		size = 0;
		capacity_and_flags = 0x80000004;
	}

	~s_havok_action_entity_list()
	{
		if ((capacity_and_flags & 0x80000000) == 0)
		{
			g_havok_block_allocator->release_block(data,
				(capacity_and_flags & 0x7fffffff) * sizeof(s_havok_island_member_entity *), 0x12);
		}
	}
};

class c_havok_island_entity_remover
{
public:
	char unknown0[8];
	s_havok_indexed_island_array active_islands;
	s_havok_indexed_island_array inactive_islands;
	char unknown20[0x114 - 0x20];
	s_havok_pending_entity_cleanup pending_compactions;

	void havok_entity_detach_from_island(c_havok_indexed_island_entity *entity);
	c_havok_world_action *havok_world_add_action(c_havok_world_action *action);
};

// The fixed island has index -1 and stays in the world even when empty. For any other empty
// island, the last entry in the active or inactive list takes its slot before deletion.
// @retail 0x30e2c0
void c_havok_island_entity_remover::havok_entity_detach_from_island(c_havok_indexed_island_entity *entity)
{
	c_havok_entity_island *island = ((s_havok_island_member_entity *)entity)->island;
	((s_havok_island_member_entity *)entity)->world = 0;
	island->havok_island_remove_entity(entity);
	if (island->index != NONE && island->entity_count == 0)
	{
		if (!island->active)
		{
			inactive_islands.data[island->index] = inactive_islands.data[inactive_islands.size - 1];
			inactive_islands.data[island->index]->index = island->index;
			inactive_islands.size--;
		}
		else
		{
			active_islands.data[island->index] = active_islands.data[active_islands.size - 1];
			active_islands.data[island->index]->index = island->index;
			active_islands.size--;
		}
		((c_havok_island_cleanup_target *)island)->destroy(1);
	}
	// The queue holds each entity until its listener, constraint and action lists are compacted.
	for (int i = 0; i < pending_compactions.size; i++)
	{
		((c_havok_entity_list_compactor *)pending_compactions.data[i])->havok_entity_compact_reference_lists();
		c_havok_referenced_object *object = (c_havok_referenced_object *)pending_compactions.data[i];
		object->reference_count--;
		if (object->reference_count == 0)
		{
			if (havok_object_is_cache_resident((long)object))
			{
				object->reference_count = 1;
			}
			else
			{
				((c_havok_island_cleanup_target *)object)->destroy(1);
			}
		}
	}
	pending_compactions.size = 0;
}

// The world skips fixed bodies and assigns the action to the first remaining body's island.
// It wakes that island if needed and queues merges with the others. An action with only fixed
// bodies still triggers the insertion event and gains a reference without joining an island.
// @retail 0x30e3b0
c_havok_world_action *c_havok_island_entity_remover::havok_world_add_action(c_havok_world_action *action)
{
	action->reference_count++;
	s_havok_action_entity_list entities;
	action->entities(&entities);
	action->world = this;
	s_havok_island_member_entity *first_movable_entity = 0;
	for (int i = 0; i < entities.size; i++)
	{
		s_havok_island_member_entity *entity = entities.data[i];
		c_havok_entity_island *island = entity->island;
		bool is_fixed_island = island->index == NONE;
		if (!is_fixed_island)
		{
			if (first_movable_entity == 0)
			{
				first_movable_entity = entity;
				((c_havok_island_membership *)island)->havok_island_add_action((s_havok_owned_island_action *)action);
				if (!island->active)
				{
					((hkWorld *)this)->havok_world_activate_island((c_havok_body_group *)island);
				}
			}
			else if (first_movable_entity->island != island)
			{
				((c_havok_island_merge_queue *)this)->havok_world_queue_island_merge((long)first_movable_entity, (long)entity);
			}
		}
	}
	havok_world_notify_action_inserted((s_havok_event_listener_groups *)this, action);
	return action;
}
