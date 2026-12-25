// A simulation island groups bodies, actions, constraints and collision pairs. It tracks the
// solver storage they need and receives changes to overlapping pairs through a second interface.
#ifndef HAVOK_SIMULATION_ISLAND_H
#define HAVOK_SIMULATION_ISLAND_H
#include "pair_island_recorder.h"
#include "layout_checks.h"

class c_havok_indexed_island_constraint;
struct s_havok_island_allocation_header;
void __cdecl havok_simulation_island_free_block(s_havok_island_allocation_header *object);

struct s_havok_island_state_flag
{
	char value;

	s_havok_island_state_flag(bool value_) : value((char)value_) {}
};

#include "havok_constraint_info.h"

inline void havok_island_free_array(void *data, long size)
{
	g_havok_block_allocator->release_block(data, size, 0x12);
}

// The high bit of the capacity marks storage the array must leave alone, including inline storage.
#define HAVOK_ISLAND_ARRAY(name, T) \
	struct name \
	{ \
		T *data; \
		long size; \
		unsigned long capacity_and_flags; \
		name() : data(0), size(0), capacity_and_flags(0x80000000) {} \
		~name() \
		{ \
			if ((capacity_and_flags & 0x80000000) == 0) \
			{ \
				havok_island_free_array(data, (capacity_and_flags & 0x7fffffff) * sizeof(T)); \
			} \
		} \
	};

struct s_havok_island_overlap_pair
{
	long first;
	long second;
};

struct s_havok_island_agent_entry
{
	float terms[4];
};

HAVOK_ISLAND_ARRAY(havok_island_actions, long)
HAVOK_ISLAND_ARRAY(havok_island_agents, s_havok_island_agent_entry)
HAVOK_ISLAND_ARRAY(island_overlap_pairs, s_havok_island_overlap_pair)

// The first four-byte body entry fits inside the array object.
struct s_havok_island_body_array
{
	long *data;
	long size;
	unsigned long capacity_and_flags;
	long storage[1];

	s_havok_island_body_array()
	{
		data = storage;
		size = 0;
		capacity_and_flags = 1 | 0x80000000;
	}

	~s_havok_island_body_array()
	{
		if ((capacity_and_flags & 0x80000000) == 0)
		{
			havok_island_free_array(data, (capacity_and_flags & 0x7fffffff) * sizeof(long));
		}
	}
};

// The ordered list starts with room for one four-byte constraint pointer inside the object.
struct s_havok_ordered_island_constraints
{
	c_havok_indexed_island_constraint **data;
	long size;
	unsigned long capacity_and_flags;
	c_havok_indexed_island_constraint *storage[1];

	s_havok_ordered_island_constraints()
	{
		data = storage;
		size = 0;
		capacity_and_flags = 1 | 0x80000000;
	}

	~s_havok_ordered_island_constraints()
	{
		if ((capacity_and_flags & 0x80000000) == 0)
		{
			havok_island_free_array(data, (capacity_and_flags & 0x7fffffff) * sizeof(c_havok_indexed_island_constraint *));
		}
	}

	int index_of(c_havok_indexed_island_constraint *constraint) const
	{
		for (int i = 0; i < size; i++)
		{
			if (data[i] == constraint)
			{
				return i;
			}
		}
		return -1;
	}

	void remove_at_ordered(int index)
	{
		size--;
		for (int i = index; i < size; i++)
		{
			data[i] = data[i + 1];
		}
	}
};

// The constructor resets solver usage while preserving the allocation word and reference count.
class c_havok_island_solver_usage : public c_havok_referenced_object
{
public:
	c_havok_island_solver_usage()
		: c_havok_referenced_object(preserve_reference()), peak(0), term_bytes(0), operation_bytes(0), motion_state_bytes(0), result_count(0)
	{
	}
	virtual ~c_havok_island_solver_usage() {}

	long peak;
	long term_bytes;
	long operation_bytes;
	long motion_state_bytes;
	long result_count;
};

// The original table at 0x414fd0 holds the destructor followed by the five solver methods in order.
// The pair listener is the second base at offset 0x1c.
class c_havok_simulation_island : public c_havok_island_solver_usage, public c_havok_broadphase_pair_listener
{
public:
	REFERENCED_NEW_WITH_RELEASE(0x2d, s_havok_island_allocation_header, havok_simulation_island_free_block)

	c_havok_simulation_island(long value);
	virtual ~c_havok_simulation_island();
	virtual void havok_island_remove_constraint(c_havok_indexed_island_constraint *constraint);
	virtual void add(c_havok_indexed_island_constraint *constraint, const s_havok_constraint_info *amount);
	virtual void remove(c_havok_indexed_island_constraint *constraint, const s_havok_constraint_info *amount);
	virtual void add_motion_state_bytes(long amount);
	virtual void remove_motion_state_bytes(long amount);

	virtual void slot_1(void const *pair);
	virtual void slot_2(void const *pair);

	long world;
	long list_index;
	s_havok_island_state_flag dirty;
	s_havok_island_state_flag is_awake;
	char unknown2a[2];
	s_havok_island_state_flag successful_check_count;
	char unknown2d[3];
	s_havok_island_state_flag can_add_pairs_directly;
	char unknown31[3];
	long short_deactivation_time;
	long long_deactivation_time;
	s_havok_island_body_array bodies;
	havok_island_actions actions;
	s_havok_ordered_island_constraints constraints;
	havok_island_agents agents;
	island_overlap_pairs pairs_74;
	island_overlap_pairs pending_pair_additions;
	island_overlap_pairs pending_pair_removals;
	char unknown98[0x10];
	long cluster_change_time;
	short cluster_change_flags;
	char needs_overflow_recovery;
};

CHECK_OFFSET(c_havok_simulation_island, peak, 0x8);
CHECK_OFFSET(c_havok_simulation_island, result_count, 0x18);
CHECK_OFFSET(c_havok_simulation_island, world, 0x20);
CHECK_OFFSET(c_havok_simulation_island, dirty, 0x28);
CHECK_OFFSET(c_havok_simulation_island, can_add_pairs_directly, 0x30);
CHECK_OFFSET(c_havok_simulation_island, bodies, 0x3c);
CHECK_OFFSET(c_havok_simulation_island, constraints, 0x58);
CHECK_OFFSET(c_havok_simulation_island, pending_pair_removals, 0x8c);
CHECK_OFFSET(c_havok_simulation_island, cluster_change_time, 0xa8);
CHECK_OFFSET(c_havok_simulation_island, needs_overflow_recovery, 0xae);
CHECK_SIZE(c_havok_simulation_island, 0xb0);

#endif
