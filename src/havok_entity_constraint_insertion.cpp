// @flags /O2 /GL- /GX
// Havok (third-party physics library): two steps run on a member with the
// owner's flag at +0x12c set, then put back as it was; and adding a member
// with the constraints that come with it, noting the pairs of members that
// the member's constraints and actions now tie together.
#include "growable_array_2d91d0.h"
#include "stack_array_30d740.h"

struct s_havok_world_entity;
class c_havok_constraint_owner;

struct s_havok_added_constraint_info
{
	long field_0;
	long field_4;
	long field_8;
	long field_c;
};

// a constraint between two members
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
	virtual void get_info(s_havok_added_constraint_info *info) {}

	char unknown4[8];
	s_havok_world_entity *first;
	s_havok_world_entity *second;
	c_havok_constraint_owner *owner;
};

ELEMENTS_2D91D0(s_havok_entity_constraints, c_havok_entity_constraint *);

class c_havok_entity_action;
ELEMENTS_2D91D0(s_havok_owned_actions, c_havok_entity_action *);

// what keeps constraints and actions: an island, or the world
class c_havok_constraint_owner
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void add_constraint(c_havok_entity_constraint *constraint, s_havok_added_constraint_info const *info) {}

	char unknown4[0x4c - 4];
	s_havok_owned_actions owned;
	s_havok_entity_constraints constraints;
};

// something acting on members, which can list them
class c_havok_entity_action
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void slot_4() {}
	virtual void slot_5() {}
	virtual void members(array_longs_30d740 *out) {}

	char unknown4[0x10 - 4];
	c_havok_constraint_owner *owner;
};

struct s_havok_world_entity
{
	char unknown0[0x40];
	bool fixed;
	c_havok_constraint_owner *island;
	char unknown48[0x88 - 0x48];
	c_havok_entity_constraint **constraints;
	long link_total;
	char unknown90[0x94 - 0x90];
	c_havok_entity_action **actions;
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

// two members something ties together
struct s_havok_entity_connection
{
	s_havok_world_entity *first;
	s_havok_world_entity *second;
};

ELEMENTS_2D91D0(s_havok_island_merge_queue, s_havok_entity_connection);

class c_havok_entity_inserter
{
public:
	char unknown0[0x20];
	s_havok_island_merge_queue pairs;
	c_havok_constraint_owner *fixed_island;
	char unknown30[0x12c - 0x30];
	char flag_12c;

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

// Temporarily locks the world while assigning the entity to an island and reinserting it in the broadphase.
// @retail 0x30f340
void c_havok_entity_inserter::havok_world_reinsert_entity(s_havok_world_entity *member)
{
	int flag = flag_12c;
	flag_12c = 1;
	havok_world_assign_entity_island(member);
	havok_broadphase_insert_entity(member);
	flag_12c = flag;
}

// adds the member, gives its island the constraints added with it, and notes
// each member its constraints and actions tie it to that is not fixed; an
// action the fixed island held moves to the member's island
// adds the member, gives its island the constraints added with it, and notes
// each member its constraints and actions tie it to that is not fixed; an
// action the fixed island held moves to the member's island
// @retail 0x30f380
void c_havok_entity_inserter::havok_world_reinsert_constrained_entity(s_havok_world_entity *member, s_havok_entity_constraints const *added)
{
	havok_world_reinsert_entity(member);
	c_havok_constraint_owner *island = member->island;
	for (int i = 0; i < added->size; i++)
	{
		island->constraints.append_copy(added->data[i]);
		s_havok_added_constraint_info info;
		added->data[i]->get_info(&info);
		island->add_constraint(added->data[i], &info);
		c_havok_entity_constraint *last = added->data[i];
		last->owner = island;
	}
	for (int j = 0; j < member->link_total; j++)
	{
		if (member->constraints[j]->type() != 11)
		{
			c_havok_entity_constraint *constraint = member->constraints[j];
			s_havok_world_entity *first = constraint->first;
			s_havok_world_entity *second;
			if (first == member && !(second = constraint->second)->fixed)
			{
				append_pair(member, second);
			}
			else if (!first->fixed)
			{
				append_pair(member, first);
			}
		}
	}
	s_havok_stack_word_array others(0x10);
	s_havok_owned_actions *owned = &fixed_island->owned;
	for (int k = 0; k < member->action_count; k++)
	{
		for (int m = 0; m < owned->size; m++)
		{
			if (member->actions[k] == owned->data[m])
			{
				((c_havok_island_membership *)island)->havok_island_add_action((s_havok_owned_island_action *)member->actions[k]);
				((c_havok_island_action_remover *)fixed_island)->havok_island_remove_action((s_havok_detachable_island_action *)owned->data[m]);
				c_havok_entity_action *last = member->actions[k];
				last->owner = island;
				break;
			}
		}
		member->actions[k]->members(&others);
		for (int n = 0; n < others.size; n++)
		{
			s_havok_world_entity *other = (s_havok_world_entity *)others.data[n];
			if (!other->fixed && other != member)
			{
				append_pair(other, member);
			}
		}
	}
}
