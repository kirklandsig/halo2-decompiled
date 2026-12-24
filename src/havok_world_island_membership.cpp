// @flags /O2 /GL- /GX
// Havok (third-party physics library): a world taking an entity out of its
// island, dropping the island when it is left empty, and flushing the pending
// list; and a world taking in an object that joins entities together, which
// merges the islands of the entities it joins.
#include "growable_array_2d91d0.h"

bool __cdecl havok_object_is_cache_resident(long value);

class c_havok_indexed_island_entity;
struct s_havok_owned_island_action;
struct s_havok_event_listener_groups;
class c_havok_body_group;

void __cdecl havok_world_notify_action_inserted(s_havok_event_listener_groups *world, void *event);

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

// an entity: the island it belongs to at +0x44
struct s_havok_island_member_entity
{
	char unknown0[8];
	long world;
	char unknownc[0x44 - 0xc];
	c_havok_entity_island *island;
};

class c_havok_island_entity_remover;

// an object joining entities: it lists them through its seventh slot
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

	unsigned short memory_size;
	unsigned short reference_count;
	long field_8;
	c_havok_island_entity_remover *world;
};

ELEMENTS_2D91D0(s_havok_indexed_island_array, c_havok_entity_island *);
ELEMENTS_2D91D0(s_havok_pending_entity_cleanup, void *);

// a list of entities that starts out in the room for four held inside it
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
			g_havok_block_allocator->release_block(data, (capacity_and_flags & 0x7fffffff) * sizeof(s_havok_island_member_entity *), 0x12);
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
	s_havok_pending_entity_cleanup pending_entity_compactions;

	void havok_entity_detach_from_island(c_havok_indexed_island_entity *entity);
	c_havok_world_action *havok_world_add_action(c_havok_world_action *joint);
};

// takes the entity out of its island; an island left empty is taken out of
// its list and deleted. Then each pending object is run and let go
// @retail 0x30e2c0
void c_havok_island_entity_remover::havok_entity_detach_from_island(c_havok_indexed_island_entity *entity)
{
	c_havok_entity_island *island = ((s_havok_island_member_entity *)entity)->island;
	((s_havok_island_member_entity *)entity)->world = 0;
	island->havok_island_remove_entity(entity);
	if (island->index != -1 && island->entity_count == 0)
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
	for (int i = 0; i < pending_entity_compactions.size; i++)
	{
		((c_havok_entity_list_compactor *)pending_entity_compactions.data[i])->havok_entity_compact_reference_lists();
		c_havok_referenced_object *object = (c_havok_referenced_object *)pending_entity_compactions.data[i];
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
	pending_entity_compactions.size = 0;
}

// the first linked entity's island takes the joint, and is woken when it
// sleeps; each other entity in another island has that island merged in
// @retail 0x30e3b0
c_havok_world_action *c_havok_island_entity_remover::havok_world_add_action(c_havok_world_action *joint)
{
	joint->reference_count++;
	s_havok_action_entity_list entities;
	joint->entities(&entities);
	joint->world = this;
	s_havok_island_member_entity *first = 0;
	for (int i = 0; i < entities.size; i++)
	{
		s_havok_island_member_entity *entity = entities.data[i];
		c_havok_entity_island *island = entity->island;
		bool unlinked = island->index == -1;
		if (!unlinked)
		{
			if (first == 0)
			{
				first = entity;
				((c_havok_island_membership *)island)->havok_island_add_action((s_havok_owned_island_action *)joint);
				if (!island->active)
				{
					((hkWorld *)this)->havok_world_activate_island((c_havok_body_group *)island);
				}
			}
			else if (first->island != island)
			{
				((c_havok_island_merge_queue *)this)->havok_world_queue_island_merge((long)first, (long)entity);
			}
		}
	}
	havok_world_notify_action_inserted((s_havok_event_listener_groups *)this, joint);
	return joint;
}
