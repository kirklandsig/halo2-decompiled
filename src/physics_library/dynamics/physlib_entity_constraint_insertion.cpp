// @flags /O2 /GL- /GX
// Puts a body back into the physics world after its motion changed between fixed and movable.
// physlib_world_reinsert_entity puts it into a simulation island, a group of bodies that the physics solves
// together, and into the broad phase, the search for overlapping bounding boxes. A body that becomes fixed
// needs no more. physlib_world_reinsert_constrained_entity is for a body that stops being fixed. It also restores
// the body's constraints (joints and contacts with other bodies), takes its actions (objects that act on bodies
// in every step) from the fixed island and queues pairs of entities whose islands may have to merge.

#include "physlib_growable_array.h"
#include "physlib_simulation_island.h"
#include "physlib_constraint_info.h"
#include "physlib_contact_constraints.h"
#include "physlib_stack_arrays.h"

enum
{
	k_physlib_action_member_initial_capacity = 0x10
};

struct s_physlib_world_entity;
class c_physlib_constraint_owner;

// This view of c_physlib_constraint in physlib_constraint_types.h needs only kind and get_info, which is info there.
// The empty slots stand for the methods before them and keep them in their places in the virtual table.
class c_physlib_entity_constraint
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

	char reference_and_listener_table[8]; // Allocation size, flags, reference count and entity callback table pointer.
	s_physlib_world_entity *first;
	s_physlib_world_entity *second;
	c_physlib_constraint_owner *owner;
};

// physlib_body_set_motion_type casts its s_physlib_constraint_stack_array in physlib_constraint_stack_storage.h
// to this list type to pass the saved constraints to reinsertion.
PHYSLIB_GROWABLE_ARRAY(s_physlib_entity_constraints, c_physlib_entity_constraint *);

class c_physlib_entity_action;
PHYSLIB_GROWABLE_ARRAY(s_physlib_owned_actions, c_physlib_entity_action *);

// The fixed island holds constraints and actions that the body can take to its new island.
// This view of c_physlib_simulation_island in physlib_simulation_island.h has its lists of both.
class c_physlib_constraint_owner
{
public:
	virtual void destructor_slot() {}
	virtual void remove_constraint(c_physlib_entity_constraint *constraint) {}
	virtual void add_constraint_usage(c_physlib_entity_constraint *constraint, s_physlib_constraint_info const *info) {}

	char unknown4[0x4c - 4];
	s_physlib_owned_actions actions;
	s_physlib_entity_constraints constraints;
};

// An action lists the entities that it acts on through its seventh virtual function.
class c_physlib_entity_action
{
public:
	virtual void destructor_slot() {}
	virtual void copy_name_slot() {}
	virtual void set_name_slot() {}
	virtual void get_type_descriptor_slot() {}
	virtual void add_referenced_object_slot() {}
	virtual void apply_action_slot() {}
	virtual void entities(action_member_array *out) {}

	unsigned short size_and_flags;
	unsigned short reference_count;
	long unknown8;
	void *world;
	c_physlib_constraint_owner *owner;
};

// The entity as reinsertion sees it: with its island, its constraints and its actions.
#define s_physlib_connected_entity_view s_physlib_world_entity
struct s_physlib_connected_entity_view
{
	char unknown0[0x40];
	bool fixed;
	c_physlib_constraint_owner *island;
	char unknown48[0x88 - 0x48];
	c_physlib_entity_constraint **constraints;
	long constraint_count;
	char unknown90[0x94 - 0x90];
	c_physlib_entity_action **actions;
	long action_count;
};
#undef s_physlib_connected_entity_view

struct s_physlib_entity_connection
{
	s_physlib_world_entity *first;
	s_physlib_world_entity *second;
};

PHYSLIB_GROWABLE_ARRAY(s_physlib_island_merge_queue, s_physlib_entity_connection);

// This view of c_physlib_entity_inserter in physlib_entity_reinsertion.h has the fixed island and the queue of island
// merges.
#define c_physlib_entity_reinsertion_view c_physlib_entity_inserter
class c_physlib_entity_reinsertion_view
{
public:
	char unknown0[0x20];
	s_physlib_island_merge_queue pairs;
	c_physlib_constraint_owner *fixed_island;
	char unknown30[0x12c - 0x30];
	char locked;

	void physlib_world_assign_entity_island(s_physlib_world_entity *entity);
	void physlib_broadphase_insert_entity(s_physlib_world_entity *entity);
	void physlib_world_reinsert_entity(s_physlib_world_entity *entity);
	void physlib_world_reinsert_constrained_entity(s_physlib_world_entity *entity,
		s_physlib_entity_constraints const *added);

	// Queues two bodies whose islands may need to merge.
	__forceinline void append_pair(s_physlib_world_entity *first, s_physlib_world_entity *second)
	{
		pairs.resize(pairs.size + 1);
		long first_count = pairs.size;
		pairs.data[first_count - 1].first = first;
		long second_count = pairs.size;
		pairs.data[second_count - 1].second = second;
	}
};
#undef c_physlib_entity_reinsertion_view

// Reinserts the entity into a simulation island and, if it has a shape, the broad phase.
// The world is locked during this work, so it queues requests to remove bodies and constraints.
// The previous state of the lock comes back at the end.
// Reinsertion keeps the entity's ID and the world's reference and skips the insertion event.
// @retail 0x30f340
void c_physlib_entity_inserter::physlib_world_reinsert_entity(s_physlib_world_entity *entity)
{
	int was_locked = locked;
	locked = 1;
	physlib_world_assign_entity_island(entity);
	physlib_broadphase_insert_entity(entity);
	locked = was_locked;
}

// Reinserts a body that stops being fixed, together with its connections.
// The new island takes the supplied constraints and any of the entity's actions held by the fixed island.
// The merge queue skips contact constraints.
// @retail 0x30f380
void c_physlib_entity_inserter::physlib_world_reinsert_constrained_entity(s_physlib_world_entity *entity, s_physlib_entity_constraints const *added)
{
	physlib_world_reinsert_entity(entity);
	c_physlib_constraint_owner *island = entity->island;

	// Restore the constraints taken from the fixed island and their solver storage totals.
	for (int i = 0; i < added->size; i++)
	{
		island->constraints.append_copy(added->data[i]);
		s_physlib_constraint_info info;
		added->data[i]->get_info(&info);
		island->add_constraint_usage(added->data[i], &info);
		c_physlib_entity_constraint *added_constraint = added->data[i];
		added_constraint->owner = island;
	}

	// Check all the entity's constraints for merges, including those already owned by other islands.
	for (int j = 0; j < entity->constraint_count; j++)
	{
		if (entity->constraints[j]->kind() != _physlib_constraint_kind_contact)
		{
			c_physlib_entity_constraint *constraint = entity->constraints[j];
			s_physlib_world_entity *first = constraint->first;
			s_physlib_world_entity *second;
			if (first == entity && !(second = constraint->second)->fixed)
			{
				append_pair(entity, second);
			}
			// When first is the entity and second is fixed, this queues a self-pair.
			// The world skips pairs already in the same island when it drains the queue.
			else if (!first->fixed)
			{
				append_pair(entity, first);
			}
		}
	}

	// An action on the fixed island moves with this body. The add and remove operations
	// each see the action through a view of its owner field.
	s_physlib_stack_word_array action_members(k_physlib_action_member_initial_capacity);
	s_physlib_owned_actions *fixed_island_actions = &fixed_island->actions;
	for (int k = 0; k < entity->action_count; k++)
	{
		for (int m = 0; m < fixed_island_actions->size; m++)
		{
			if (entity->actions[k] == fixed_island_actions->data[m])
			{
				((c_physlib_island_membership *)island)->physlib_island_add_action((s_physlib_owned_island_action *)entity->actions[k]);
				((c_physlib_island_action_remover *)fixed_island)->physlib_island_remove_action(
					(s_physlib_detachable_island_action *)fixed_island_actions->data[m]);
				// Removing the action clears the owner just set by physlib_island_add_action.
				c_physlib_entity_action *moved_action = entity->actions[k];
				moved_action->owner = island;
				break;
			}
		}

		// Every action can connect islands, even if it stayed with its previous owner.
		// The temporary array holds the addresses of all bodies in the action as words.
		entity->actions[k]->entities(&action_members);
		for (int n = 0; n < action_members.size; n++)
		{
			s_physlib_world_entity *other = (s_physlib_world_entity *)action_members.data[n];
			if (!other->fixed && other != entity)
			{
				append_pair(other, entity);
			}
		}
	}
}
