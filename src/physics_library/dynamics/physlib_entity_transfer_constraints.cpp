// @flags /O2 /GL- /GX
// Two steps of taking a body out of its simulation island, a group of bodies that the physics solves together.
// physlib_world_detach_entity takes out any entity, for a later reinsertion. In a locked world it queues the removal
// and keeps the entity alive until then. physlib_entity_transfer_fixed_connections is for a body that becomes fixed.
// It first hands the non-contact constraints (joints) and actions (objects that act on bodies every step) that connect
// no other movable body to the fixed island, then detaches the body. Both functions stand below the views of
// the objects that they touch.
#include "physlib_constraint_entities.h"
#include "physlib_growable_array.h"
#include "physlib_simulation_island.h"
#include "physlib_constraint_info.h"
#include "physlib_contact_constraints.h"
#include "physlib_stack_arrays.h"
#include "physlib_island_membership.h"

enum
{
	k_physlib_action_entity_stack_capacity = 0x10
};

// The island that owns a constraint: the body's current island or the fixed island. Its view stands below.
// Both islands track solver storage for their constraints.
class c_physlib_constraint_transfer_owner;

// This view of c_physlib_constraint in physlib_constraint_types.h needs only kind and get_info, which is info there.
// The first five slots belong to c_physlib_named_reference. The next three describe solver results and validity.
class c_physlib_transferable_constraint
{
public:
	virtual void destructor_slot() {}
	virtual void copy_name_slot() {}
	virtual void set_name_slot() {}
	virtual void get_type_descriptor_slot() {}
	virtual void add_referenced_object_slot() {}
	virtual void runtime_slot() {}
	virtual void result_count_slot() {}
	virtual void valid_slot() {}
	virtual long kind() { return 0; }
	virtual void build(s_physlib_solver_input const *input, s_physlib_solver_output *output) {}
	virtual void get_info(s_physlib_constraint_info *info) {}

	char reference_fields_and_listener_vtable[8];
	c_physlib_indexed_island_entity *first;
	c_physlib_indexed_island_entity *second;
	c_physlib_constraint_transfer_owner *owner;

	void set_owner(c_physlib_constraint_transfer_owner *owner_)
	{
		owner = owner_;
	}
};

PHYSLIB_GROWABLE_ARRAY(s_physlib_transferable_constraints, c_physlib_transferable_constraint *);

// This view of c_physlib_simulation_island in physlib_simulation_island.h has its list of constraints.
class c_physlib_constraint_transfer_owner
{
public:
	virtual void destructor_slot() {}
	virtual void remove_constraint(c_physlib_transferable_constraint *constraint) {}
	virtual void add_constraint_usage(c_physlib_transferable_constraint *constraint, s_physlib_constraint_info const *info) {}
	virtual void subtract_constraint_usage(c_physlib_transferable_constraint *constraint, s_physlib_constraint_info const *info) {}

	char island_fields_before_constraints[0x58 - 4];
	s_physlib_transferable_constraints constraints;
};

// An action lists the entities that it acts on through its seventh virtual function.
// The first five slots handle destruction, names, the type descriptor and referenced objects.
// The sixth applies the action at each simulation step.
class c_physlib_transferable_action
{
public:
	virtual void destructor_slot() {}
	virtual void copy_name_slot() {}
	virtual void set_name_slot() {}
	virtual void get_type_descriptor_slot() {}
	virtual void add_referenced_object_slot() {}
	virtual void apply_action_slot() {}
	virtual void entities(action_member_array *out) {}

	char action_fields_before_owner[0x10 - 4];
	c_physlib_constraint_transfer_owner *owner;

	void set_owner(c_physlib_constraint_transfer_owner *owner_)
	{
		owner = owner_;
	}
};

// The entity as the transfer sees it: with its island and its actions.
class c_physlib_indexed_island_entity : public c_physlib_referenced_object
{
public:
	char entity_fields_through_motion[0x40 - sizeof(c_physlib_referenced_object)];
	bool fixed;
	c_physlib_constraint_transfer_owner *island;
	char material_through_constraints[0x94 - 0x48];
	c_physlib_transferable_action **actions;
	long action_count;
};

CHECK_OFFSET(c_physlib_indexed_island_entity, fixed, 0x40);
CHECK_OFFSET(c_physlib_indexed_island_entity, actions, 0x94);

PHYSLIB_GROWABLE_ARRAY(s_physlib_pending_detachments, c_physlib_indexed_island_entity *);

// This view of c_physlib_entity_remover in physlib_entity_reinsertion.h has the fixed island and the queue of removals.
// The macro turns the name of the view into c_physlib_entity_remover, so the methods below belong to that class.
#define c_physlib_entity_transfer_view c_physlib_entity_remover
class c_physlib_entity_transfer_view
{
public:
	char world_fields_before_merge_count[0x24];
	int pending_merge_count;
	char pending_merge_capacity_and_flags[0x2c - 0x28];
	c_physlib_constraint_transfer_owner *fixed_island;
	char world_fields_before_removals[0xf0 - 0x30];
	s_physlib_pending_detachments removals;
	char world_fields_before_lock[0x12c - 0xfc];
	char locked;

	void physlib_broadphase_remove_entity(c_physlib_indexed_island_entity *entity);
	s_physlib_entity_removal_result physlib_world_detach_entity(c_physlib_indexed_island_entity *entity);
	void physlib_entity_transfer_fixed_connections(c_physlib_indexed_island_entity *entity);
};
#undef c_physlib_entity_transfer_view

// Detaches the entity from the broad phase and its island so that the world can reinsert it.
// Returns true if this happens immediately. The broad phase tracks possible collisions by box overlap.
// Immediate detachment finishes pending island merges, keeps the world's reference and skips removal notifications.
// A locked world queues removal and returns false. The queue later runs the usual removal only if the entity
// still belongs to an island. The queue releases its reference either way.
// @retail 0x30f8d0
s_physlib_entity_removal_result c_physlib_entity_remover::physlib_world_detach_entity(c_physlib_indexed_island_entity *entity)
{
	if (locked == 1)
	{
		removals.append(entity);
		// The queue holds a reference in the entity's common object header.
		entity->reference_count++;
		return s_physlib_entity_removal_result(false);
	}
	// Each operation uses its own view of the world or the entity.
	if (pending_merge_count > 0)
	{
		((c_physlib_island_merger *)this)->physlib_world_flush_island_merges();
	}
	physlib_broadphase_remove_entity(entity);
	((c_physlib_entity_list_compactor *)entity)->physlib_entity_compact_constraints();
	((c_physlib_world_island_membership *)this)->physlib_entity_detach_from_island(entity);
	return s_physlib_entity_removal_result(true);
}

// Transfers eligible constraints and actions to the fixed island, then requests detachment of the body
// that becomes fixed. The fixed island takes constraints whose other body is fixed, except for contact
// constraints. It also takes actions that involve no other movable body.
// A locked world queues the detachment after these transfers.
// @retail 0x30f960
void c_physlib_entity_remover::physlib_entity_transfer_fixed_connections(c_physlib_indexed_island_entity *entity)
{
	c_physlib_constraint_transfer_owner *island = entity->island;
	for (int i = 0; i < island->constraints.size; i++)
	{
		if (island->constraints.data[i]->kind() != _physlib_constraint_kind_contact)
		{
			if ((island->constraints.data[i]->first == entity && island->constraints.data[i]->second->fixed) ||
				(island->constraints.data[i]->second == entity && island->constraints.data[i]->first->fixed))
			{
				s_physlib_transferable_constraints *constraints = &island->constraints;
				c_physlib_transferable_constraint *moved = island->constraints.data[i];
				constraints->size--;
				for (int j = i; j < constraints->size; j++)
				{
					constraints->data[j] = constraints->data[j + 1];
				}

				// Transfer the constraint's solver storage totals along with its ownership.
				s_physlib_constraint_info info;
				moved->get_info(&info);
				island->subtract_constraint_usage(moved, &info);
				fixed_island->constraints.append(moved);
				fixed_island->add_constraint_usage(moved, &info);
				moved->set_owner(fixed_island);
				i--;
			}
		}
	}
	// An action can move only if every other body it lists is fixed.
	s_physlib_stack_word_array action_members(k_physlib_action_entity_stack_capacity);
	for (int k = 0; k < entity->action_count; k++)
	{
		entity->actions[k]->entities(&action_members);
		for (int m = 0; m < action_members.size; m++)
		{
			// The stack array stores entity addresses as words.
			c_physlib_indexed_island_entity const *other =
				(c_physlib_indexed_island_entity const *)action_members.data[m];
			if (!other->fixed && other != entity)
			{
				goto next;
			}
		}
		// The two island interfaces take different views of the same action.
		((c_physlib_island_membership *)fixed_island)->physlib_island_add_action((s_physlib_owned_island_action *)entity->actions[k]);
		((c_physlib_island_action_remover *)island)->physlib_island_remove_action(
			(s_physlib_detachable_island_action *)entity->actions[k]);
		// Removing the action clears the owner just set by physlib_island_add_action.
		entity->actions[k]->set_owner(fixed_island);
next:;
	}
	physlib_world_detach_entity(entity);
}
