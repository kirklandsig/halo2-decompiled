// @flags /O2 /GL- /GX
// The world groups connected entities into simulation islands. This file takes an entity out of its
// island, which can leave the island empty, and adds actions to the world. An action is an object that
// works on one or more entities. Its island calls it in every step before the bodies move.
// The action's movable entities must share one island, so adding an action can make the world
// merge several islands. An action with only fixed entities joins no island.
// The casts of `this` reach other views of the same world. Each declares the part that one group of functions uses.
#include "havok_constraint_entities.h"
#include "havok_growable_array.h"
#include "havok_simulation_island.h"
#include "havok_reference.h"
#include "havok_world_membership_events.h"
#include "havok_island_membership.h"
#include "havok_components.h"

// Any object with a virtual destructor, here an island or an entity.
class c_havok_island_cleanup_target
{
public:
	virtual void destroy(unsigned int flags) = 0;
};

// This view of an entity names the world and the simulation island that it belongs to.
struct s_havok_island_member_entity
{
	char unknown0[8];
	long world;
	char unknownc[0x44 - 0xc];
	c_havok_entity_island *island;
};

// An action as the world adds it. The first five slots are those of c_havok_object_base (havok_object_base.h).
// The island calls apply_action_slot before bodies move. entities appends the action's entities to a list.
class c_havok_world_action
{
public:
	virtual void destructor_slot() {}
	virtual void copy_name_slot() {}
	virtual void set_name_slot() {}
	virtual void get_type_descriptor_slot() {}
	virtual void add_referenced_object_slot() {}
	virtual void apply_action_slot() {}
	virtual void entities(void *list) {}

	unsigned short size_and_flags;
	unsigned short reference_count;
	long unknown8;
	c_havok_world_island_membership *world;
};

// The list that an action fills with its entities. Up to four pointers fit in the list itself. The high bit of
// the capacity keeps the destructor from freeing this embedded storage.
struct s_havok_action_entity_list
{
	enum { k_embedded_entity_count = 4 };

	s_havok_island_member_entity **data;
	int size;
	int capacity_and_flags;
	s_havok_island_member_entity *embedded[k_embedded_entity_count];

	s_havok_action_entity_list()
	{
		data = embedded;
		size = 0;
		capacity_and_flags = k_embedded_entity_count | k_havok_array_unowned_flag;
	}

	~s_havok_action_entity_list()
	{
		if ((capacity_and_flags & k_havok_array_unowned_flag) == 0)
		{
			g_havok_block_allocator->release_block(data,
				(capacity_and_flags & k_havok_array_capacity_mask) * sizeof(s_havok_island_member_entity *),
				k_havok_array_block_tag);
		}
	}
};

// Takes the entity out of its island and deletes the island if that leaves it empty. The last entry in
// the active or inactive list takes the slot of the deleted island. The fixed island has index NONE and
// stays in the world even when empty. The call also closes the gaps in the lists of all entities
// that are queued for compaction.
// @retail 0x30e2c0
void c_havok_world_island_membership::havok_entity_detach_from_island(c_havok_indexed_island_entity *entity)
{
	c_havok_entity_island *island = ((s_havok_island_member_entity *)entity)->island;
	((s_havok_island_member_entity *)entity)->world = 0;
	island->havok_island_remove_entity((c_havok_indexed_island_entity_view *)entity);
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
		((c_havok_island_cleanup_target *)island)->destroy(k_havok_destroy_free_storage_flag);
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
				((c_havok_island_cleanup_target *)object)->destroy(k_havok_destroy_free_storage_flag);
			}
		}
	}
	pending_compactions.size = 0;
}

// Adds the action to the world and to the island of its first movable body, and returns the action.
// The world wakes that island if needed and queues merges with the islands of the other movable bodies.
// An action with only fixed bodies still triggers the insertion event and gains a reference without
// joining an island.
// @retail 0x30e3b0
c_havok_world_action *c_havok_world_island_membership::havok_world_add_action(c_havok_world_action *action)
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
