// A simulation island groups bodies, actions, constraints and collision pairs. It tracks the
// solver storage they need and receives changes to overlapping pairs through a second interface.
#ifndef HAVOK_SIMULATION_ISLAND_H
#define HAVOK_SIMULATION_ISLAND_H
#include "pair_island_recorder.h"
#include <stddef.h>

class c_havok_indexed_island_entity;
struct s_havok_island_allocation_header;
void __cdecl havok_simulation_island_free_block(s_havok_island_allocation_header *object);

struct s_havok_island_state_flag
{
	char value;

	s_havok_island_state_flag(bool value_) : value((char)value_) {}
};

// Adding a constraint can raise the peak term size. Removing one reduces only the running totals.
struct s_havok_constraint_storage_requirements
{
	long maximum_term_bytes;
	long term_bytes;
	long operation_bytes;
	long result_count;
};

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

// The ordered list starts with room for one four-byte entity pointer inside the object.
struct s_havok_ordered_island_constraints
{
	c_havok_indexed_island_entity **data;
	long size;
	unsigned long capacity_and_flags;
	c_havok_indexed_island_entity *storage[1];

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
			havok_island_free_array(data, (capacity_and_flags & 0x7fffffff) * sizeof(c_havok_indexed_island_entity *));
		}
	}

	int index_of(c_havok_indexed_island_entity *entity) const
	{
		for (int i = 0; i < size; i++)
		{
			if (data[i] == entity)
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
// The pair listener at offset 0x1c uses the table at 0x414fc4.
class c_havok_simulation_island : public c_havok_island_solver_usage, public c_havok_broadphase_pair_listener
{
public:
	REFERENCED_NEW_WITH_RELEASE(0x2d, s_havok_island_allocation_header, havok_simulation_island_free_block)

	c_havok_simulation_island(long value);
	virtual ~c_havok_simulation_island();
	virtual void havok_island_remove_constraint(c_havok_indexed_island_entity *entity);
	virtual void add(c_havok_indexed_island_entity *entity, const s_havok_constraint_storage_requirements *amount);
	virtual void remove(c_havok_indexed_island_entity *entity, const s_havok_constraint_storage_requirements *amount);
	virtual void add_14(long amount);
	virtual void remove_14(long amount);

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
	havok_island_actions longs_4c;
	s_havok_ordered_island_constraints ordered;
	havok_island_agents vectors_68;
	island_overlap_pairs pairs_74;
	island_overlap_pairs pairs_80;
	island_overlap_pairs pending_pair_removals;
	char unknown98[0x10];
	long contact_flags_time;
	short contact_flags;
	char needs_overflow_recovery;
};

typedef char assert_owner_317280_peak[(offsetof(c_havok_simulation_island, peak) == 0x8) ? 1 : -1];
typedef char assert_owner_317280_field_18[(offsetof(c_havok_simulation_island, result_count) == 0x18) ? 1 : -1];
typedef char assert_owner_317280_field_20[(offsetof(c_havok_simulation_island, world) == 0x20) ? 1 : -1];
typedef char assert_owner_317280_dirty[(offsetof(c_havok_simulation_island, dirty) == 0x28) ? 1 : -1];
typedef char assert_owner_317280_flag_30[(offsetof(c_havok_simulation_island, can_add_pairs_directly) == 0x30) ? 1 : -1];
typedef char assert_owner_317280_longs_3c[(offsetof(c_havok_simulation_island, bodies) == 0x3c) ? 1 : -1];
typedef char assert_owner_317280_ordered[(offsetof(c_havok_simulation_island, ordered) == 0x58) ? 1 : -1];
typedef char assert_owner_317280_pairs_8c[(offsetof(c_havok_simulation_island, pending_pair_removals) == 0x8c) ? 1 : -1];
typedef char assert_owner_317280_field_a8[(offsetof(c_havok_simulation_island, contact_flags_time) == 0xa8) ? 1 : -1];
typedef char assert_owner_317280_flag_ae[(offsetof(c_havok_simulation_island, needs_overflow_recovery) == 0xae) ? 1 : -1];
typedef char assert_owner_317280_size[(sizeof(c_havok_simulation_island) == 0xb0) ? 1 : -1];

#endif
