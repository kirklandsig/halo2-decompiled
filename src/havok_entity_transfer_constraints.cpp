// @flags /O2 /GL- /GX
// Havok (third-party physics library): removing an entity from the world, or
// queueing it for removal while the world is locked; and first moving the
// constraints and actions that tie it only to fixed entities from its island
// to the world.
#include "growable_array_2d91d0.h"
#include "stack_array_30d740.h"

class c_havok_indexed_island_entity;
class c_havok_constraint_transfer_owner;

struct s_havok_constraint_transfer_info
{
	long field_0;
	long field_4;
	long field_8;
	long field_c;
};

// a constraint between two entities
class c_havok_transferable_constraint
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void slot_4() {}
	virtual void slot_5() {}
	virtual void slot_6() {}
	virtual void slot_7() {}
	virtual long type() { return 0; }
	virtual void slot_9() {}
	virtual void get_info(s_havok_constraint_transfer_info *info) {}

	char unknown4[8];
	c_havok_indexed_island_entity *first;
	c_havok_indexed_island_entity *second;
	c_havok_constraint_transfer_owner *owner;

	void set_owner(c_havok_constraint_transfer_owner *owner_)
	{
		owner = owner_;
	}
};

ELEMENTS_2D91D0(s_havok_transferable_constraints, c_havok_transferable_constraint *);

// what keeps constraints: an island, or the world
class c_havok_constraint_transfer_owner
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void add_constraint(c_havok_transferable_constraint *constraint, s_havok_constraint_transfer_info const *info) {}
	virtual void remove_constraint(c_havok_transferable_constraint *constraint, s_havok_constraint_transfer_info const *info) {}

	char unknown4[0x58 - 4];
	s_havok_transferable_constraints constraints;
};

// something acting on entities, which can list them
class c_havok_transferable_action
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void slot_4() {}
	virtual void slot_5() {}
	virtual void entities(action_member_array *out) {}

	char unknown4[0x10 - 4];
	c_havok_constraint_transfer_owner *owner;

	void set_owner(c_havok_constraint_transfer_owner *owner_)
	{
		owner = owner_;
	}
};

class c_havok_indexed_island_entity
{
public:
	char unknown0[0x40];
	bool fixed;
	c_havok_constraint_transfer_owner *island;
	char unknown48[0x94 - 0x48];
	c_havok_transferable_action **actions;
	long action_count;
};

struct s_havok_owned_island_action;
struct s_havok_detachable_island_action;

class c_havok_island_membership
{
public:
	void havok_island_add_action(s_havok_owned_island_action *member);
};

class c_havok_island_action_remover
{
public:
	void havok_island_remove_action(s_havok_detachable_island_action *entry);
};

// whether the entity was removed now, given back by value
struct s_havok_entity_removal_result
{
	bool value;

	s_havok_entity_removal_result(bool value_)
	{
		value = value_;
	}
};

ELEMENTS_2D91D0(s_havok_pending_detachments, c_havok_indexed_island_entity *);

class c_havok_island_merger
{
public:
	void havok_world_flush_island_merges();
};

class c_havok_entity_list_compactor
{
public:
	void havok_entity_compact_constraints();
};

class c_havok_island_entity_remover
{
public:
	void havok_entity_detach_from_island(c_havok_indexed_island_entity *entity);
};

class c_havok_entity_remover
{
public:
	char unknown0[0x24];
	int pending_count;
	char unknown28[0x2c - 0x28];
	c_havok_constraint_transfer_owner *constraint_owner;
	char unknown30[0xf0 - 0x30];
	s_havok_pending_detachments removals;
	char unknownfc[0x12c - 0xfc];
	char locked;

	void havok_broadphase_remove_entity(c_havok_indexed_island_entity *entity);
	s_havok_entity_removal_result havok_world_detach_entity(c_havok_indexed_island_entity *entity);
	void havok_entity_transfer_fixed_connections(c_havok_indexed_island_entity *entity);
};

// Detaches the entity from the broad phase and its island, or queues removal if the world is locked.
// @retail 0x30f8d0
s_havok_entity_removal_result c_havok_entity_remover::havok_world_detach_entity(c_havok_indexed_island_entity *entity)
{
	if (locked == 1)
	{
		removals.append(entity);
		((c_havok_referenced_object *)entity)->reference_count++;
		return s_havok_entity_removal_result(false);
	}
	if (pending_count > 0)
	{
		((c_havok_island_merger *)this)->havok_world_flush_island_merges();
	}
	havok_broadphase_remove_entity(entity);
	((c_havok_entity_list_compactor *)entity)->havok_entity_compact_constraints();
	((c_havok_island_entity_remover *)this)->havok_entity_detach_from_island(entity);
	return s_havok_entity_removal_result(true);
}

// the entity's island gives up to the world each constraint whose other
// entity is fixed, and each action all of whose other entities are fixed;
// then the entity is removed
// @retail 0x30f960
void c_havok_entity_remover::havok_entity_transfer_fixed_connections(c_havok_indexed_island_entity *entity)
{
	c_havok_constraint_transfer_owner *island = entity->island;
	for (int i = 0; i < island->constraints.size; i++)
	{
		if (island->constraints.data[i]->type() != 11)
		{
		if ((island->constraints.data[i]->first == entity && island->constraints.data[i]->second->fixed) ||
			(island->constraints.data[i]->second == entity && island->constraints.data[i]->first->fixed))
		{
			s_havok_transferable_constraints *constraints = &island->constraints;
			c_havok_transferable_constraint *moved = island->constraints.data[i];
			constraints->size--;
			for (int j = i; j < constraints->size; j++)
			{
				constraints->data[j] = constraints->data[j + 1];
			}
			s_havok_constraint_transfer_info info;
			moved->get_info(&info);
			island->remove_constraint(moved, &info);
			constraint_owner->constraints.append(moved);
			constraint_owner->add_constraint(moved, &info);
			moved->set_owner(constraint_owner);
			i--;
		}
		}
	}
	s_havok_stack_word_array others(0x10);
	for (int k = 0; k < entity->action_count; k++)
	{
		entity->actions[k]->entities(&others);
		for (int m = 0; m < others.size; m++)
		{
			c_havok_indexed_island_entity const *other = (c_havok_indexed_island_entity const *)others.data[m];
			if (!other->fixed && other != entity)
			{
				goto next;
			}
		}
		((c_havok_island_membership *)constraint_owner)->havok_island_add_action((s_havok_owned_island_action *)entity->actions[k]);
		((c_havok_island_action_remover *)island)->havok_island_remove_action((s_havok_detachable_island_action *)entity->actions[k]);
		entity->actions[k]->set_owner(constraint_owner);
next:;
	}
	havok_world_detach_entity(entity);
}
