// @flags /O2 /GL-
// The island records bodies, constraints and actions but takes a reference only to constraints. Only bodies and constraints
// contribute to its solver storage totals. An overlap with another island can wait here
// until this island runs its broad phase.
#include "havok_simulation_island.h"

class c_havok_member_size_source
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void slot_4() {}
	virtual long output_size() { return 0; }
};

struct s_havok_indexed_island_body
{
	char unknown0[0x3c];
	c_havok_member_size_source *motion;
	char unknown40[0x44 - 0x40];
	c_havok_island_membership *owner;
	char unknown48[0x58 - 0x48];
	long index;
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
	virtual void info(s_havok_constraint_info *description) {}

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

// Queues the overlap for this island's next sweep.
// @retail 0x316c50
void c_havok_island_membership::havok_island_queue_pair(s_havok_overlap_pair const *pair)
{
	pairs.append_copy(*pair);
}

// Adds the body to the island and records its position in the island's array.
// The body's motion contributes to solver storage.
// @retail 0x316c90
void c_havok_island_membership::havok_island_add_entity(s_havok_indexed_island_body *member)
{
	member->owner = this;
	bodies.append(member);
	member->index = bodies.size - 1;
	add_motion_state_bytes(member->motion->output_size());
}

// Adds the constraint to the island. The island holds a reference to it and accounts
// for its solver requirements.
// @retail 0x316cf0
void c_havok_island_membership::havok_island_add_constraint(c_havok_owned_island_constraint *member)
{
	s_havok_constraint_info solver_usage;
	constraints.append_copy(member);
	member->info(&solver_usage);
	add_constraint_usage(member, &solver_usage);
	member->reference_count++;
	member->owner = this;
}

// Adds the action to the island without taking another reference.
// @retail 0x316d60
void c_havok_island_membership::havok_island_add_action(s_havok_owned_island_action *member)
{
	actions.append(member);
	member->owner = this;
}
