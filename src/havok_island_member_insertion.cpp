// @flags /O2 /GL-
// The island takes ownership of bodies, constraints and actions. Only bodies and constraints
// contribute to its solver storage totals. An overlap with another island can wait here
// until this island runs its broad phase.
#include "havok_growable_array.h"

struct s_havok_pending_island_pair
{
	long first;
	long second;
};

class c_havok_member_size_source
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void slot_4() {}
	virtual long slot_5() { return 0; }
};

class c_havok_island_membership;

struct s_havok_indexed_island_body
{
	char unknown0[0x3c];
	c_havok_member_size_source *motion;
	char unknown40[0x44 - 0x40];
	c_havok_island_membership *owner;
	char unknown48[0x58 - 0x48];
	long index;
};

struct s_havok_constraint_usage
{
	long words[4];
};

class c_havok_owned_island_constraint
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
	virtual void slot_8() {}
	virtual void slot_9() {}
	virtual void slot_10(s_havok_constraint_usage *description) {}

	unsigned short unknown4;
	unsigned short reference_count;
	char unknown8[0x14 - 8];
	c_havok_island_membership *owner;
};

struct s_havok_owned_island_action
{
	char unknown0[0x10];
	c_havok_island_membership *owner;
};

HAVOK_GROWABLE_ARRAY(s_havok_island_entity_array, s_havok_indexed_island_body *);
HAVOK_GROWABLE_ARRAY(s_havok_island_action_array, s_havok_owned_island_action *);
HAVOK_GROWABLE_ARRAY(s_havok_island_constraint_array, c_havok_owned_island_constraint *);
HAVOK_GROWABLE_ARRAY(s_havok_island_pair_array, s_havok_pending_island_pair);

class c_havok_island_membership
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2(c_havok_owned_island_constraint *member, s_havok_constraint_usage *description) {}
	virtual void slot_3() {}
	virtual void slot_4(long motion_state_bytes) {}

	char unknown4[0x3c - 4];
	s_havok_island_entity_array shaped_members;
	char unknown48[0x4c - 0x48];
	s_havok_island_action_array owned_members;
	s_havok_island_constraint_array described_members;
	char unknown64[0x74 - 0x64];
	s_havok_island_pair_array pairs;

	void havok_island_queue_pair(s_havok_pending_island_pair const *pair);
	void havok_island_add_entity(s_havok_indexed_island_body *member);
	void havok_island_add_constraint(c_havok_owned_island_constraint *member);
	void havok_island_add_action(s_havok_owned_island_action *member);
};

// @retail 0x316c50
void c_havok_island_membership::havok_island_queue_pair(s_havok_pending_island_pair const *pair)
{
	pairs.append_copy(*pair);
}

// A body's index gives its position in the island's array. Its motion contributes to solver storage.
// @retail 0x316c90
void c_havok_island_membership::havok_island_add_entity(s_havok_indexed_island_body *member)
{
	member->owner = this;
	shaped_members.append(member);
	member->index = shaped_members.size - 1;
	slot_4(member->motion->slot_5());
}

// The island holds a reference to the constraint and accounts for its solver requirements.
// @retail 0x316cf0
void c_havok_island_membership::havok_island_add_constraint(c_havok_owned_island_constraint *member)
{
	s_havok_constraint_usage solver_usage;
	described_members.append_copy(member);
	member->slot_10(&solver_usage);
	slot_2(member, &solver_usage);
	member->reference_count++;
	member->owner = this;
}

// @retail 0x316d60
void c_havok_island_membership::havok_island_add_action(s_havok_owned_island_action *member)
{
	owned_members.append(member);
	member->owner = this;
}
