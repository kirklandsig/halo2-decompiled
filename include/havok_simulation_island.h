/* A simulation island groups bodies, actions, constraints and collision pairs. It tracks the
   solver storage they need and receives changes to overlapping pairs through a second interface. */

#ifndef HAVOK_SIMULATION_ISLAND_H
#define HAVOK_SIMULATION_ISLAND_H

#include "havok_overlap_pair.h"
#include "pair_island_recorder.h"
#include "havok_constraint_info.h"
#include "layout_checks.h"

enum
{
	k_havok_island_inline_capacity = 1,
	k_havok_island_memory_class = 0x2d
};

class c_havok_indexed_island_constraint;
struct s_havok_island_allocation_header;

/* Return the block using the size recorded before island construction. */
void __cdecl havok_simulation_island_free_block(s_havok_island_allocation_header *island);

/* A byte in the island state. */
struct s_havok_island_state_flag
{
	char value;

	s_havok_island_state_flag(bool initial_state) : value((char)initial_state) {}
};

/* Release an owned array with its allocation size in bytes. */
inline void havok_island_free_array(void *data, long size)
{
	g_havok_block_allocator->release_block(data, size, k_havok_array_block_tag);
}

/* The high bit of the capacity marks storage the array must leave alone, including inline storage. */
#define HAVOK_ISLAND_ARRAY(name, T) \
	struct name \
	{ \
		T *data; \
		long size; \
		unsigned long capacity_and_flags; \
		name() : data(0), size(0), capacity_and_flags(k_havok_array_unowned_flag) {} \
		~name() \
		{ \
			if ((capacity_and_flags & k_havok_array_unowned_flag) == 0) \
			{ \
				havok_island_free_array(data, \
					(capacity_and_flags & k_havok_array_capacity_mask) * sizeof(T)); \
			} \
		} \
	};

/* The merge, listener and time search views give these pointers their respective interfaces.
   One cached overlap. The four words hold two endpoint addresses, the agent and the first-contact
   search step. Zero starts at the base tolerance. Negative steps skip the time search. */
struct s_havok_island_agent_entry
{
	void *first;
	void *second;
	void *agent;
	long search_step;
};
CHECK_SIZE(s_havok_island_agent_entry, 0x10);

HAVOK_ISLAND_ARRAY(havok_island_actions, long)
HAVOK_ISLAND_ARRAY(havok_island_agents, s_havok_island_agent_entry)
HAVOK_ISLAND_ARRAY(island_overlap_pairs, s_havok_stack_pair_entry)

/* The first four-byte body entry fits inside the array object. */
struct s_havok_island_body_array
{
	long *data;
	long size;
	unsigned long capacity_and_flags;
	long storage[k_havok_island_inline_capacity];

	s_havok_island_body_array()
	{
		data = storage;
		size = 0;
		capacity_and_flags = k_havok_island_inline_capacity | k_havok_array_unowned_flag;
	}

	~s_havok_island_body_array()
	{
		if ((capacity_and_flags & k_havok_array_unowned_flag) == 0)
		{
			havok_island_free_array(data,
				(capacity_and_flags & k_havok_array_capacity_mask) * sizeof(long));
		}
	}
};

/* The ordered list starts with room for one four-byte constraint pointer inside the object. */
struct s_havok_ordered_island_constraints
{
	c_havok_indexed_island_constraint **data;
	long size;
	unsigned long capacity_and_flags;
	c_havok_indexed_island_constraint *storage[k_havok_island_inline_capacity];

	s_havok_ordered_island_constraints()
	{
		data = storage;
		size = 0;
		capacity_and_flags = k_havok_island_inline_capacity | k_havok_array_unowned_flag;
	}

	~s_havok_ordered_island_constraints()
	{
		if ((capacity_and_flags & k_havok_array_unowned_flag) == 0)
		{
			havok_island_free_array(data, (capacity_and_flags & k_havok_array_capacity_mask) *
				sizeof(c_havok_indexed_island_constraint *));
		}
	}

	/* Return the first matching position or NONE. */
	int index_of(c_havok_indexed_island_constraint *constraint) const
	{
		for (int i = 0; i < size; i++)
		{
			if (data[i] == constraint)
			{
				return i;
			}
		}
		return NONE;
	}

	/* The index must be valid. Slide later entries down to preserve their order. */
	void remove_at_ordered(int index)
	{
		size--;
		for (int i = index; i < size; i++)
		{
			data[i] = data[i + 1];
		}
	}
};

/* The constructor resets solver usage while preserving the allocation word and reference count. */
class c_havok_island_solver_usage : public c_havok_referenced_object
{
public:
	c_havok_island_solver_usage()
		: c_havok_referenced_object(preserve_reference()), peak(0), term_bytes(0), operation_bytes(0),
		  motion_state_bytes(0), result_count(0)
	{
	}
	virtual ~c_havok_island_solver_usage() {}

	long peak; /* Largest term size in bytes seen so far. Removing a constraint leaves it unchanged. */
	long term_bytes;
	long operation_bytes;
	long motion_state_bytes;
	long result_count;
};

/* The world owns the island. Its broad phase listener merges and removes overlapping pairs. */
class c_havok_simulation_island : public c_havok_island_solver_usage, public c_havok_broadphase_pair_listener
{
public:
	REFERENCED_NEW_WITH_RELEASE(k_havok_island_memory_class, s_havok_island_allocation_header,
		havok_simulation_island_free_block)

	/* Start awake with empty lists and accept new pairs immediately. */
	c_havok_simulation_island(long owning_world);
	virtual ~c_havok_simulation_island();

	/* Unlink an existing constraint, deduct its solver costs, mark the island dirty and drop its reference. */
	virtual void havok_island_remove_constraint(c_havok_indexed_island_constraint *constraint);

	/* Adjust solver totals only. The caller manages membership. */
	virtual void add(c_havok_indexed_island_constraint *constraint, const s_havok_constraint_info *amount);
	virtual void remove(c_havok_indexed_island_constraint *constraint, const s_havok_constraint_info *amount);
	virtual void add_motion_state_bytes(long amount);
	virtual void remove_motion_state_bytes(long amount);

	/* Merge a new overlap in key order or defer it to the chosen island. */
	virtual void slot_1(void const *pair);

	/* End the cached agent or cancel a pending addition. */
	virtual void slot_2(void const *pair);

	long world;
	long list_index; /* Index in the world's active or inactive list, NONE for the fixed island. */
	s_havok_island_state_flag dirty; /* Removing a body, action, constraint or overlap requests a split check. */
	s_havok_island_state_flag is_awake;
	char unknown2a[2];
	/* The sixth unanimous strict vote permits sleep and resets the count. A failed vote leaves it intact. */
	char successful_check_count;
	char unknown2d[3];
	/* Other islands queue new overlaps here after integration or waking, until this island finishes its sweep. */
	s_havok_island_state_flag can_add_pairs_directly;
	char unknown31[3];
	/* Reset both as words to match the original code. c_havok_island_deactivation_timers
	   accumulates seconds in these same fields as floats. */
	long short_deactivation_time; /* Seconds accumulated for the strict test. */
	long long_deactivation_time; /* Seconds accumulated for the relaxed test. */

	s_havok_island_body_array bodies;
	havok_island_actions actions;
	s_havok_ordered_island_constraints constraints;
	havok_island_agents agents;
	island_overlap_pairs deferred_pairs; /* Folded into new overlaps on the next sweep. */
	/* The fixed body recorder fills these two queues. */
	island_overlap_pairs pending_pair_additions;
	island_overlap_pairs pending_pair_removals;

	/* During dispatch these four pointers hold the world's collision input, the next and end positions
	   in the old pair list and the next write position in the temporary list. */
	char pair_dispatch_state[0x10];
	long cluster_change_time; /* Game tick of the last cluster change, initially NONE. */
	short cluster_change_flags; /* Changes in cluster_change_time's tick. Bit 0 for entering, bit 1 for leaving. */
	char needs_overflow_recovery; /* Set when overflow use changes during collision detection or a merge. */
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
