/* A simulation island groups bodies the world solves together and puts to sleep together.
   Actions, constraints and overlapping bounds link movable bodies when the world uses separate
   islands. Otherwise they join the first active island. Fixed bodies share a separate island.
   c_physlib_simulation_island is the whole record, so start there. It has the island's members, its collision
   pairs and the amounts of memory that the solver needs for it. The classes after it are views. Each one
   repeats only the part of the record that one group of functions needs. Most views start at the island.
   c_physlib_overlap_pair_merger and c_physlib_island_pair_cache start at its second interface, 0x1c bytes into
   the island.
   A split check looks for groups of bodies in an island that nothing links any longer. The first group
   stays and each other group gets an island of its own (physlib_island_splitting.cpp). */

#ifndef PHYSLIB_SIMULATION_ISLAND_H
#define PHYSLIB_SIMULATION_ISLAND_H

#include "physlib_overlap_pair.h"
#include "physlib_growable_array.h"
#include "pair_island_recorder.h"
#include "physlib_constraint_info.h"
#include "layout_checks.h"

enum
{
	k_physlib_island_inline_capacity = 1,
	k_physlib_island_memory_class = 0x2d
};

class c_physlib_indexed_island_constraint;
struct s_physlib_block_header;

/* Releases the island's block to the allocator using the size recorded before construction. */
void __cdecl physlib_simulation_island_free_block(s_physlib_block_header *island);

/* A byte in the island state. */
struct s_physlib_island_state_flag
{
	char value;

	s_physlib_island_state_flag(bool initial_state) : value((char)initial_state) {}
};

/* Release an owned array with its allocation size in bytes. */
inline void physlib_island_free_array(void *data, long size)
{
	g_physlib_block_allocator->release_block(data, size, k_physlib_array_block_tag);
}

/* Defines an array type that starts empty and frees its block on destruction.
   The high bit of the capacity marks storage the array must not free, including inline storage. */
#define PHYSLIB_ISLAND_ARRAY(name, T) \
	struct name \
	{ \
		T *data; \
		long size; \
		unsigned long capacity_and_flags; \
		name() : data(0), size(0), capacity_and_flags(k_physlib_array_unowned_flag) {} \
		~name() \
		{ \
			if ((capacity_and_flags & k_physlib_array_unowned_flag) == 0) \
			{ \
				physlib_island_free_array(data, \
					(capacity_and_flags & k_physlib_array_capacity_mask) * sizeof(T)); \
			} \
		} \
	};

/* An entry records two bodies whose bounds overlap. The agent finds their contacts.
   Without an agent, search_step is unused and may be unset. A nonnegative step counts increments
   added to the base tolerance for the initial test. A failed test adds one more increment before
   the search for a time when the contacts pass the separation test. The game's increment is negative,
   allowing deeper overlap.
   A negative step skips the search but still allows contact collection. */
struct s_physlib_island_agent_entry
{
	void *first; /* first and second point to each body's box index and ID. Entries sort by first ID, then second. */
	void *second;
	void *agent;
	long search_step;
};
CHECK_SIZE(s_physlib_island_agent_entry, 0x10);

PHYSLIB_ISLAND_ARRAY(physlib_island_actions, long)
PHYSLIB_ISLAND_ARRAY(physlib_island_agents, s_physlib_island_agent_entry)
PHYSLIB_ISLAND_ARRAY(island_overlap_pairs, s_physlib_overlap_pair)

/* The first four-byte body entry fits inside the array object. */
struct s_physlib_island_body_array
{
	long *data;
	long size;
	unsigned long capacity_and_flags;
	long storage[k_physlib_island_inline_capacity];

	s_physlib_island_body_array()
	{
		data = storage;
		size = 0;
		capacity_and_flags = k_physlib_island_inline_capacity | k_physlib_array_unowned_flag;
	}

	~s_physlib_island_body_array()
	{
		if ((capacity_and_flags & k_physlib_array_unowned_flag) == 0)
		{
			physlib_island_free_array(data,
				(capacity_and_flags & k_physlib_array_capacity_mask) * sizeof(long));
		}
	}
};

/* The ordered list starts with room for one four-byte constraint pointer inside the object. */
struct s_physlib_ordered_island_constraints
{
	c_physlib_indexed_island_constraint **data;
	long size;
	unsigned long capacity_and_flags;
	c_physlib_indexed_island_constraint *storage[k_physlib_island_inline_capacity];

	s_physlib_ordered_island_constraints()
	{
		data = storage;
		size = 0;
		capacity_and_flags = k_physlib_island_inline_capacity | k_physlib_array_unowned_flag;
	}

	~s_physlib_ordered_island_constraints()
	{
		if ((capacity_and_flags & k_physlib_array_unowned_flag) == 0)
		{
			physlib_island_free_array(data, (capacity_and_flags & k_physlib_array_capacity_mask) *
				sizeof(c_physlib_indexed_island_constraint *));
		}
	}

	/* Return the first matching position or NONE. */
	int index_of(c_physlib_indexed_island_constraint *constraint) const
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

	/* Remove the constraint and slide later entries down to preserve their order. The index must be valid. */
	void remove_at_ordered(int index)
	{
		size--;
		for (int i = index; i < size; i++)
		{
			data[i] = data[i + 1];
		}
	}
};

/* What the solver needs for the island's bodies and constraints. All totals are in bytes except result_count.
   physlib_island_constraint_solver.cpp lays out the solver's memory by them.
   The constructor sets them to zero and leaves the allocation word and the reference count as they are. */
class c_physlib_island_solver_usage : public c_physlib_referenced_object
{
public:
	c_physlib_island_solver_usage()
		: c_physlib_referenced_object(preserve_reference()), maximum_term_bytes(0), term_bytes(0), operation_bytes(0),
		  motion_state_bytes(0), result_count(0)
	{
	}
	virtual ~c_physlib_island_solver_usage() {}

	/* A term is a vector in a solver row. maximum_term_bytes keeps the largest byte count
	   that any one addition reports as its maximum or its actual row storage.
	   Removing a constraint leaves this maximum unchanged. */
	long maximum_term_bytes;
	long term_bytes; /* Total bytes for the rows of the current constraints. */
	long operation_bytes; /* The same for their operations, without the one that ends them all. */
	long motion_state_bytes; /* Total bytes for the records that the bodies' motions write. */
	long result_count; /* The number of rows. Each has a result of its own. */
};

/* The world owns the island. Its broad phase listener tracks box overlaps,
   merging new pairs and removing those that have separated. */
class c_physlib_simulation_island : public c_physlib_island_solver_usage, public c_physlib_broadphase_pair_listener
{
public:
	PHYSLIB_REFERENCED_NEW(k_physlib_island_memory_class)

	/* Start awake with empty lists and accept new pairs immediately. */
	c_physlib_simulation_island(long owning_world);
	virtual ~c_physlib_simulation_island();

	/* Unlink an existing constraint, deduct its solver costs, mark the island dirty and drop its reference. */
	virtual void physlib_island_remove_constraint(c_physlib_indexed_island_constraint *constraint);

	/* Change the solver totals by what a constraint or a body needs. The caller manages membership. */
	virtual void add_constraint_usage(c_physlib_indexed_island_constraint *constraint, const s_physlib_constraint_info *amount);
	virtual void subtract_constraint_usage(c_physlib_indexed_island_constraint *constraint, const s_physlib_constraint_info *amount);
	virtual void add_motion_state_bytes(long amount);
	virtual void remove_motion_state_bytes(long amount);

	/* Merge an overlap into the sorted list or queue it on the other island if it cannot accept pairs directly.
	   The merge cursor only moves forward. Supply pairs in order of first ID, then second,
	   with the smaller ID first in each pair. Existing pairs keep their agents. */
	virtual void pair_added(void const *pair);

	/* Mark the island for a split check and remove the first matching overlap, pending or stored.
	   If it has an agent, call cleanup on the agent and then its contact manager.
	   The shared manager for ignored contacts stays alive. */
	virtual void pair_removed(void const *pair);

	long world;
	long list_index; /* Index in the world's active or inactive list, NONE for the fixed island. */
	s_physlib_island_state_flag dirty; /* Removing a body, action, constraint or overlap requests a split check. */
	s_physlib_island_state_flag is_awake;
	char bytes_before_strict_check_count[2];
	/* Both timed sleep tests require every body's deactivator to agree. The strict test takes precedence
	   and allows sleep on the sixth unanimous vote, which resets this count.
	   Failed votes and the one-vote relaxed test leave the count intact.
	   An explicit sleep request bypasses both tests. */
	char successful_strict_check_count;
	char bytes_before_pair_flag[3];
	/* While this flag is false, other islands put new overlaps in this island's deferred_pairs.
	   Integration or waking clears the flag. The island sweeps its bodies' bounding boxes to find
	   overlaps that begin or end. It processes deferred pairs with the new overlaps and sets
	   the flag when the sweep finishes. */
	s_physlib_island_state_flag can_add_pairs_directly;
	char bytes_before_sleep_timers[3];
	/* Reset both as words to match the original code. c_physlib_island_deactivation_timers
	   accumulates seconds in these same fields as floats. */
	long strict_elapsed_seconds; /* Seconds accumulated for the strict test. */
	long relaxed_elapsed_seconds; /* Seconds accumulated for the relaxed test. */

	s_physlib_island_body_array bodies;
	physlib_island_actions actions;
	s_physlib_ordered_island_constraints constraints;
	physlib_island_agents agents;
	island_overlap_pairs deferred_pairs; /* Folded into new overlaps on the next sweep. */
	/* c_physlib_pair_island_recorder fills these two queues when a fixed body enters or leaves the world. */
	island_overlap_pairs pending_pair_additions;
	island_overlap_pairs pending_pair_removals;

	/* During dispatch these four pointers hold the world's collision input, the next and end positions
	   in the old pair list and the next write position in the temporary list. */
	char pair_dispatch_state[0x10];
	/* The game tick of the last change in cluster_change_flags, or NONE before the first. A cluster is a region of the
	   level that can become active or inactive. */
	long cluster_change_time;
	/* What happened in that tick. Bit 0 means an inactive object of this island passed the active cluster
	   test, even if it stayed inactive. Bit 1 means an active object failed the test and became inactive. */
	short cluster_change_flags;
	/* Asks physlib_recover_pending_islands to clean up this island. Set when the amount of extra memory in use changes
	   while the island finds its collisions or merges with another. */
	char needs_overflow_recovery;
};

CHECK_OFFSET(c_physlib_simulation_island, maximum_term_bytes, 0x8);
CHECK_OFFSET(c_physlib_simulation_island, result_count, 0x18);
CHECK_OFFSET(c_physlib_simulation_island, world, 0x20);
CHECK_OFFSET(c_physlib_simulation_island, dirty, 0x28);
CHECK_OFFSET(c_physlib_simulation_island, can_add_pairs_directly, 0x30);
CHECK_OFFSET(c_physlib_simulation_island, bodies, 0x3c);
CHECK_OFFSET(c_physlib_simulation_island, constraints, 0x58);
CHECK_OFFSET(c_physlib_simulation_island, pending_pair_removals, 0x8c);
CHECK_OFFSET(c_physlib_simulation_island, cluster_change_time, 0xa8);
CHECK_OFFSET(c_physlib_simulation_island, needs_overflow_recovery, 0xae);
CHECK_SIZE(c_physlib_simulation_island, 0xb0);

// The next two views start at the island's pair listener, at offset 0x1c, because both pair callbacks get that
// address. An offset here is 0x1c less than in the whole island.
struct s_physlib_overlap_key_pair;
struct s_physlib_pair_filter_world;
struct s_physlib_pair_collision_input;
struct s_physlib_sorted_pair_record;

// Adds a new overlap while the island merges its sorted agent entries.
class c_physlib_overlap_pair_merger
{
public:
	long pair_listener_vtable;
	s_physlib_pair_filter_world *world;
	long index;
	bool dirty;
	bool is_awake;
	char sleep_state[0x14 - 0xe];
	bool can_add_pairs_directly;
	char fields_before_agent_count[0x50 - 0x15];
	long old_record_count; // The size of the island's agents.
	char agent_capacity_and_pair_queues[0x7c - 0x54];
	// The island's pair_dispatch_state.
	s_physlib_pair_collision_input *collision_input;
	s_physlib_sorted_pair_record *cursor;
	s_physlib_sorted_pair_record *end;
	s_physlib_sorted_pair_record *out;

	void physlib_island_add_pair(s_physlib_overlap_key_pair const *pair);
};

struct s_physlib_cached_pair_key;
struct s_physlib_pair_agent_record;

struct s_physlib_pending_pair_list
{
	s_physlib_cached_pair_key *data;
	int size;
};

struct s_physlib_pair_agent_list
{
	s_physlib_pair_agent_record *data;
	int size;
};

// Removes an overlap that has ended. During a merge, next points to the first unread record and written to
// the next output slot.
class c_physlib_island_pair_cache
{
public:
	char listener_world_and_index[0xc];
	bool dirty;
	char fields_before_agents[0x4c - 0xd];
	s_physlib_pair_agent_list records; // The island's agents.
	char agent_capacity_and_flags[0x58 - 0x54];
	s_physlib_pending_pair_list pairs; // The island's deferred_pairs.
	char pair_capacity_queues_and_collision_input[0x80 - 0x60];
	s_physlib_pair_agent_record *next;
	s_physlib_pair_agent_record *end;
	s_physlib_pair_agent_record *written;

	void physlib_island_remove_pair(s_physlib_cached_pair_key const *pair);
};

CHECK_OFFSET(c_physlib_overlap_pair_merger, old_record_count, 0x50);
CHECK_OFFSET(c_physlib_overlap_pair_merger, cursor, 0x80);
CHECK_OFFSET(c_physlib_island_pair_cache, dirty, 0xc);
CHECK_OFFSET(c_physlib_island_pair_cache, next, 0x80);

class c_physlib_indexed_island_entity_view;

// Removes a body that belongs to this island and marks the island for a split check.
// The last body fills the gap. The departing body loses its island and index.
// The world uses index to remove empty islands except the fixed one.
// The virtual functions have the order of c_physlib_simulation_island.
class c_physlib_entity_island
{
public:
	virtual void destructor_slot() {}
	virtual void remove_constraint_slot() {}
	virtual void add_constraint_usage_slot() {}
	virtual void subtract_constraint_usage(c_physlib_indexed_island_constraint *constraint, s_physlib_constraint_info *amount) {}
	virtual void add_motion_state_bytes(long change) {}

	char reference_fields_through_world[0x24 - 4];
	long index; // The whole island calls it list_index.
	bool dirty;
	bool active; // The whole island calls it is_awake.
	char sleep_and_sweep_state[0x3c - 0x2a];
	c_physlib_indexed_island_entity_view **entities;
	int entity_count;
	char body_capacity_storage_and_actions[0x14];

	void physlib_island_remove_entity(c_physlib_indexed_island_entity_view *entity);
};

CHECK_OFFSET(c_physlib_entity_island, index, 0x24);
CHECK_OFFSET(c_physlib_entity_island, dirty, 0x28);
CHECK_OFFSET(c_physlib_entity_island, active, 0x29);
CHECK_OFFSET(c_physlib_entity_island, entities, 0x3c);
CHECK_OFFSET(c_physlib_entity_island, entity_count, 0x40);

// The result indicates whether the world detached the entity immediately.
struct s_physlib_entity_removal_result
{
	bool value;

	s_physlib_entity_removal_result(bool value_)
	{
		value = value_;
	}
};

struct s_physlib_indexed_island_body;
struct s_physlib_owned_island_action;
class c_physlib_owned_island_constraint;

PHYSLIB_GROWABLE_ARRAY(s_physlib_island_entity_array, s_physlib_indexed_island_body *);
PHYSLIB_GROWABLE_ARRAY(s_physlib_island_action_array, s_physlib_owned_island_action *);
PHYSLIB_GROWABLE_ARRAY(s_physlib_island_constraint_array, c_physlib_owned_island_constraint *);
PHYSLIB_GROWABLE_ARRAY(s_physlib_island_pair_array, s_physlib_overlap_pair);

// Adds members to the island and queues overlaps for the next sweep.
// Each member keeps the address of its island. The island takes a reference only to constraints.
// The virtual functions have the order of c_physlib_simulation_island.
class c_physlib_island_membership
{
public:
	virtual void destructor_slot() {}
	virtual void remove_constraint_slot() {}
	virtual void add_constraint_usage(c_physlib_owned_island_constraint *member, s_physlib_constraint_info *description) {}
	virtual void subtract_constraint_usage_slot() {}
	virtual void add_motion_state_bytes(long motion_state_bytes) {}

	char reference_fields_through_dirty[0x29 - 4];
	bool active; // The whole island calls it is_awake.
	char sleep_and_sweep_state[0x3c - 0x2a];
	s_physlib_island_entity_array bodies;
	char inline_body_storage[0x4c - 0x48];
	s_physlib_island_action_array actions;
	s_physlib_island_constraint_array constraints;
	char constraint_storage_and_agents[0x74 - 0x64];
	s_physlib_island_pair_array pairs; // The island's deferred_pairs.

	void physlib_island_queue_pair(s_physlib_overlap_pair const *pair);
	void physlib_island_add_entity(s_physlib_indexed_island_body *member);
	void physlib_island_add_constraint(c_physlib_owned_island_constraint *member);
	void physlib_island_add_action(s_physlib_owned_island_action *member);
};

CHECK_OFFSET(c_physlib_island_membership, active, 0x29);
CHECK_OFFSET(c_physlib_island_membership, bodies, 0x3c);
CHECK_OFFSET(c_physlib_island_membership, actions, 0x4c);
CHECK_OFFSET(c_physlib_island_membership, constraints, 0x58);
CHECK_OFFSET(c_physlib_island_membership, pairs, 0x74);

struct s_physlib_detachable_island_action;

// Removing an action shifts later entries down to preserve their order.
struct s_physlib_ordered_island_actions
{
	s_physlib_detachable_island_action **data;
	long size;
	long capacity_and_flags;

	int index_of(s_physlib_detachable_island_action const *entry) const
	{
		for (int i = 0; i < size; i++)
		{
			if (data[i] == entry)
			{
				return i;
			}
		}
		return NONE;
	}

	void erase_slot(int index)
	{
		size--;
		for (int i = index; i < size; i++)
		{
			data[i] = data[i + 1];
		}
	}
};

// Removes an action from this island's list and marks the island for a split check.
// Removal clears the owner. If the action already has a new owner, the caller must restore it.
class c_physlib_island_action_remover
{
public:
	char fields_before_dirty[0x28];
	bool dirty;
	char fields_before_actions[0x23];
	s_physlib_ordered_island_actions entries; // The island's actions.

	void physlib_island_remove_action(s_physlib_detachable_island_action *entry);
};

CHECK_OFFSET(c_physlib_island_action_remover, dirty, 0x28);
CHECK_OFFSET(c_physlib_island_action_remover, entries, 0x4c);

#endif
