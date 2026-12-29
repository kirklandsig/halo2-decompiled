// @flags /O2 /GL-
// Adds bodies, constraints, actions and waiting overlaps to an island, a group of bodies simulated together.
// Actions update their bodies once per step. The island takes a reference only to constraints.
// Only bodies and constraints contribute to its solver storage totals. An overlap with another island can wait
// in this island's queue until it runs its broad phase, the sweep for overlapping bounding boxes.
#include "physlib_simulation_island.h"

class c_physlib_member_size_source
{
public:
	virtual void destructor_slot() {}
	virtual void integrate_slot() {}
	virtual void apply_accumulated_slot() {}
	virtual void write_state_slot() {}
	virtual void read_state_slot() {}
	virtual long output_size() { return 0; }
};

struct s_physlib_indexed_island_body
{
	char unknown0[0x3c];
	c_physlib_member_size_source *motion;
	char unknown40[0x44 - 0x40];
	c_physlib_island_membership *owner;
	char unknown48[0x58 - 0x48];
	long index;
};

class c_physlib_owned_island_constraint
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
	virtual void kind_slot() {}
	virtual void build_slot() {}
	virtual void info(s_physlib_constraint_info *description) {}

	unsigned short size_and_flags;
	unsigned short reference_count;
	char unknown8[0x14 - 8];
	c_physlib_island_membership *owner;
};

struct s_physlib_owned_island_action
{
	char unknown0[0x10];
	c_physlib_island_membership *owner;
};

// Queues the overlap for this island's next sweep.
// @retail 0x316c50
void c_physlib_island_membership::physlib_island_queue_pair(s_physlib_overlap_pair const *pair)
{
	pairs.append_copy(*pair);
}

// Adds the body to the island and records its position in the island's array.
// The body's motion contributes to solver storage.
// @retail 0x316c90
void c_physlib_island_membership::physlib_island_add_entity(s_physlib_indexed_island_body *member)
{
	member->owner = this;
	bodies.append(member);
	member->index = bodies.size - 1;
	add_motion_state_bytes(member->motion->output_size());
}

// Adds the constraint to the island. The island holds a reference to it and accounts
// for its solver requirements.
// @retail 0x316cf0
void c_physlib_island_membership::physlib_island_add_constraint(c_physlib_owned_island_constraint *member)
{
	s_physlib_constraint_info solver_usage;
	constraints.append_copy(member);
	member->info(&solver_usage);
	add_constraint_usage(member, &solver_usage);
	member->reference_count++;
	member->owner = this;
}

// Adds the action to the island without taking another reference.
// @retail 0x316d60
void c_physlib_island_membership::physlib_island_add_action(s_physlib_owned_island_action *member)
{
	actions.append(member);
	member->owner = this;
}
