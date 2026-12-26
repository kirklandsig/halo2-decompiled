// @flags /O2 /GL- /GX
// When an entity stops being fixed, reinsertion restores its constraints and queues pairs of entities whose
// constraints or actions may require their simulation islands to merge.

#include "havok_growable_array.h"
#include "havok_simulation_island.h"
#include "havok_constraint_info.h"
#include "havok_stack_arrays.h"

enum e_havok_constraint_kind
{
	_havok_constraint_kind_contact = 11
};

enum
{
	k_havok_action_member_initial_capacity = 0x10
};

struct s_havok_world_entity;
class c_havok_constraint_owner;

class c_havok_entity_constraint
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
	virtual void get_info(s_havok_constraint_info *info) {}

	char unknown4[8];
	s_havok_world_entity *first;
	s_havok_world_entity *second;
	c_havok_constraint_owner *owner;
};

// This typed list also reads the detached pointers in havok_constraint_stack_storage.h.
HAVOK_GROWABLE_ARRAY(s_havok_entity_constraints, c_havok_entity_constraint *);

class c_havok_entity_action;
HAVOK_GROWABLE_ARRAY(s_havok_owned_actions, c_havok_entity_action *);

// The fixed island holds constraints and actions that the body can take to its new island.
class c_havok_constraint_owner
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void add_constraint_usage(c_havok_entity_constraint *constraint, s_havok_constraint_info const *info) {}

	char unknown4[0x4c - 4];
	s_havok_owned_actions owned;
	s_havok_entity_constraints constraints;
};

class c_havok_entity_action
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void slot_4() {}
	virtual void slot_5() {}
	virtual void members(action_member_array *out) {}

	char unknown4[0x10 - 4];
	c_havok_constraint_owner *owner;
};

// The entity as reinsertion sees it: with its island, its constraints and its actions.
#define s_havok_connected_entity_view s_havok_world_entity
struct s_havok_connected_entity_view
{
	char unknown0[0x40];
	bool fixed;
	c_havok_constraint_owner *island;
	char unknown48[0x88 - 0x48];
	c_havok_entity_constraint **constraints;
	long constraint_count;
	char unknown90[0x94 - 0x90];
	c_havok_entity_action **actions;
	long action_count;
};
#undef s_havok_connected_entity_view

struct s_havok_entity_connection
{
	s_havok_world_entity *first;
	s_havok_world_entity *second;
};

HAVOK_GROWABLE_ARRAY(s_havok_island_merge_queue, s_havok_entity_connection);

// This view of c_havok_entity_inserter in havok_entity_reinsertion.h has the fixed island and the queue of island
// merges.
#define c_havok_entity_reinsertion_view c_havok_entity_inserter
class c_havok_entity_reinsertion_view
{
public:
	char unknown0[0x20];
	s_havok_island_merge_queue pairs;
	c_havok_constraint_owner *fixed_island;
	char unknown30[0x12c - 0x30];
	char locked;

	void havok_world_assign_entity_island(s_havok_world_entity *member);
	void havok_broadphase_insert_entity(s_havok_world_entity *member);
	void havok_world_reinsert_entity(s_havok_world_entity *member);
	void havok_world_reinsert_constrained_entity(s_havok_world_entity *member, s_havok_entity_constraints const *added);

	__forceinline void append_pair(s_havok_world_entity *first, s_havok_world_entity *second)
	{
		pairs.resize(pairs.size + 1);
		long first_count = pairs.size;
		pairs.data[first_count - 1].first = first;
		long second_count = pairs.size;
		pairs.data[second_count - 1].second = second;
	}
};
#undef c_havok_entity_reinsertion_view

// Reinserts the entity into a simulation island and, if it has a shape, the broad phase while the world is locked.
// Reinsertion keeps the entity's ID and the world's reference and skips the insertion event.
// @retail 0x30f340
void c_havok_entity_inserter::havok_world_reinsert_entity(s_havok_world_entity *member)
{
	int was_locked = locked;
	locked = 1;
	havok_world_assign_entity_island(member);
	havok_broadphase_insert_entity(member);
	locked = was_locked;
}

// The new island takes the supplied constraints and any of the entity's actions held by the fixed island.
// The merge queue skips contact constraints.
// @retail 0x30f380
void c_havok_entity_inserter::havok_world_reinsert_constrained_entity(s_havok_world_entity *member, s_havok_entity_constraints const *added)
{
	havok_world_reinsert_entity(member);
	c_havok_constraint_owner *island = member->island;

	// Restore the constraints taken from the fixed island and their solver storage totals.
	for (int i = 0; i < added->size; i++)
	{
		island->constraints.append_copy(added->data[i]);
		s_havok_constraint_info info;
		added->data[i]->get_info(&info);
		island->add_constraint_usage(added->data[i], &info);
		c_havok_entity_constraint *added_constraint = added->data[i];
		added_constraint->owner = island;
	}

	// Check all the entity's constraints for merges, including those already owned by other islands.
	for (int j = 0; j < member->constraint_count; j++)
	{
		if (member->constraints[j]->type() != _havok_constraint_kind_contact)
		{
			c_havok_entity_constraint *constraint = member->constraints[j];
			s_havok_world_entity *first = constraint->first;
			s_havok_world_entity *second;
			if (first == member && !(second = constraint->second)->fixed)
			{
				append_pair(member, second);
			}
			// When first is the member and second is fixed, this queues a self-pair.
			// The world skips pairs already in the same island when it drains the queue.
			else if (!first->fixed)
			{
				append_pair(member, first);
			}
		}
	}
	s_havok_stack_word_array action_members(k_havok_action_member_initial_capacity);
	s_havok_owned_actions *fixed_island_actions = &fixed_island->owned;
	for (int k = 0; k < member->action_count; k++)
	{
		for (int m = 0; m < fixed_island_actions->size; m++)
		{
			if (member->actions[k] == fixed_island_actions->data[m])
			{
				((c_havok_island_membership *)island)->havok_island_add_action((s_havok_owned_island_action *)member->actions[k]);
				((c_havok_island_action_remover *)fixed_island)->havok_island_remove_action(
					(s_havok_detachable_island_action *)fixed_island_actions->data[m]);
				// Removing the action clears the owner just set by havok_island_add_action.
				c_havok_entity_action *moved_action = member->actions[k];
				moved_action->owner = island;
				break;
			}
		}

		// Every action can connect islands, even if it stayed with its previous owner.
		member->actions[k]->members(&action_members);
		for (int n = 0; n < action_members.size; n++)
		{
			s_havok_world_entity *other = (s_havok_world_entity *)action_members.data[n];
			if (!other->fixed && other != member)
			{
				append_pair(other, member);
			}
		}
	}
}
