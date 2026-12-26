// @flags /O2 /GL- /GX
// The fixed island takes over eligible connections when a body becomes fixed.
// A locked world queues the removal and keeps the entity alive until it can detach it.
#include "havok_growable_array.h"
#include "havok_stack_arrays.h"

enum
{
	_havok_constraint_kind_contact = 11,
	k_havok_action_entity_stack_capacity = 0x10
};

class c_havok_indexed_island_entity;
// Both the body's current island and the fixed island track solver storage for their constraints.
class c_havok_constraint_transfer_owner;

struct s_havok_constraint_transfer_info
{
	long field_0;
	long field_4;
	long field_8;
	long field_c;
};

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

HAVOK_GROWABLE_ARRAY(s_havok_transferable_constraints, c_havok_transferable_constraint *);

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

struct s_havok_entity_removal_result
{
	bool value;

	s_havok_entity_removal_result(bool value_)
	{
		value = value_;
	}
};

HAVOK_GROWABLE_ARRAY(s_havok_pending_detachments, c_havok_indexed_island_entity *);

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
	c_havok_constraint_transfer_owner *fixed_island;
	char unknown30[0xf0 - 0x30];
	s_havok_pending_detachments removals;
	char unknownfc[0x12c - 0xfc];
	char locked;

	void havok_broadphase_remove_entity(c_havok_indexed_island_entity *entity);
	s_havok_entity_removal_result havok_world_detach_entity(c_havok_indexed_island_entity *entity);
	void havok_entity_transfer_fixed_connections(c_havok_indexed_island_entity *entity);
};

// A queued removal returns false. Immediate detachment finishes pending island merges,
// then removes the entity from the broad phase and its island. The world keeps its reference
// and skips removal notifications because the body will be reinserted.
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

// Before requesting removal, the fixed island takes constraints whose other body is fixed, except for contact constraints.
// It also takes actions that involve no other movable body.
// @retail 0x30f960
void c_havok_entity_remover::havok_entity_transfer_fixed_connections(c_havok_indexed_island_entity *entity)
{
	c_havok_constraint_transfer_owner *island = entity->island;
	for (int i = 0; i < island->constraints.size; i++)
	{
		if (island->constraints.data[i]->type() != _havok_constraint_kind_contact)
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

				// Transfer the constraint's solver storage totals along with its ownership.
				s_havok_constraint_transfer_info info;
				moved->get_info(&info);
				island->remove_constraint(moved, &info);
				fixed_island->constraints.append(moved);
				fixed_island->add_constraint(moved, &info);
				moved->set_owner(fixed_island);
				i--;
			}
		}
	}
	s_havok_stack_word_array action_members(k_havok_action_entity_stack_capacity);
	for (int k = 0; k < entity->action_count; k++)
	{
		entity->actions[k]->entities(&action_members);
		for (int m = 0; m < action_members.size; m++)
		{
			c_havok_indexed_island_entity const *other = (c_havok_indexed_island_entity const *)action_members.data[m];
			if (!other->fixed && other != entity)
			{
				goto next;
			}
		}
		((c_havok_island_membership *)fixed_island)->havok_island_add_action((s_havok_owned_island_action *)entity->actions[k]);
		((c_havok_island_action_remover *)island)->havok_island_remove_action(
			(s_havok_detachable_island_action *)entity->actions[k]);
		// Removing the action clears the owner just set by havok_island_add_action.
		entity->actions[k]->set_owner(fixed_island);
next:;
	}
	havok_world_detach_entity(entity);
}
