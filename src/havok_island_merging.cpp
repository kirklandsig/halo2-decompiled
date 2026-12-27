// @flags /O2 /GL- /GX
// Merging two islands lets the physics solver advance both groups of bodies together.
// havok_world_merge_islands, near the end, transfers bodies, actions and constraints to the first island.
// It merges sorted collision records by endpoint ID and appends overlaps awaiting the next
// bounding box sweep. It combines solver storage totals and preserves requests for a connectivity check or recovery.
// Actions run on bodies each step. Constraints include joints and contacts.
// Only disconnected groups of bodies split into separate islands.
// Recovery cleans up an island after a change in its use of overflow memory.
#include "havok_growable_array.h"
#include "havok_stack_arrays.h"
#include "havok_island_membership.h"
#include "havok_components.h"

// The pair points to the box index and object ID inside each body.
struct s_havok_pair_body_id
{
	long sweep_box_index;
	unsigned long id;

	unsigned long read_id() const { return id; }
};

class c_havok_island_pair_contact_manager
{
public:
	virtual void destructor_slot() {}
	virtual void add_contact_slot() {}
	virtual void remove_contact_slot() {}
	virtual void contacts_processed_slot() {}
	virtual void cleanup() {}
};

class c_havok_island_pair_agent
{
public:
	virtual void destructor_slot() {}
	virtual void penetration_query_slot() {}
	virtual void closest_points_query_slot() {}
	virtual void linear_cast_slot() {}
	virtual void process_collision_slot() {}
	virtual void cleanup() {}

	long size_and_reference_count;
	c_havok_island_pair_contact_manager *contact_manager;
};

// The broad phase finds overlaps between bounding boxes. Each pair stores its endpoints
// in ID order. The agent finds contacts and the contact manager tracks them between steps.
// search_step records where to start the search for the time of first contact.
// Zero uses the base tolerance. A positive value counts increments above that tolerance.
struct s_havok_island_collision_pair
{
	s_havok_pair_body_id const *first;
	s_havok_pair_body_id const *second;
	c_havok_island_pair_agent *agent;
	long search_step;
};

// Returns true if the left pair comes before the right pair in ID order.
// The first endpoint's ID decides the order. The second endpoint's ID breaks ties.
inline bool havok_pair_is_earlier(s_havok_island_collision_pair const *left, s_havok_island_collision_pair const *right)
{
	s_havok_pair_body_id const *const left_first = left->first;
	s_havok_pair_body_id const *const right_first = right->first;
	unsigned long const left_first_id = left_first->read_id();
	if (left_first_id < right_first->read_id())
	{
		return true;
	}
	if (left->first->read_id() == right->first->read_id())
	{
		s_havok_pair_body_id const *const left_second = left->second;
		s_havok_pair_body_id const *const right_second = right->second;
		return left_second->read_id() < right_second->read_id();
	}
	return false;
}

inline bool havok_pair_has_same_bodies(s_havok_island_collision_pair const &left, s_havok_island_collision_pair const &right)
{
	return left.first->read_id() == right.first->read_id() && left.second->read_id() == right.second->read_id();
}

HAVOK_GROWABLE_ARRAY(s_havok_sorted_collision_pairs, s_havok_island_collision_pair);

inline long havok_collision_pair_count(s_havok_sorted_collision_pairs const &pairs)
{
	return pairs.size;
}

// Merge the two sorted lists into the destination. A duplicate releases the source pair's agent
// and contact manager, leaving the destination copy for a later comparison or the final tail.
// @retail 0x30ed40
static void __cdecl havok_island_merge_pairs(s_havok_sorted_collision_pairs *destination, s_havok_sorted_collision_pairs const *source)
{
	s_havok_stack_vector_buffer copy_storage(havok_collision_pair_count(*destination));
	// Each stack vector has room for one 16-byte collision record.
	s_havok_sorted_collision_pairs *copy = (s_havok_sorted_collision_pairs *)&copy_storage;
	copy->resize(havok_collision_pair_count(*destination));
	for (int i = 0; i < havok_collision_pair_count(*destination); i++)
	{
		copy->data[i] = destination->data[i];
	}
	destination->resize(destination->size + source->size);
	int source_cursor = 0;
	int copy_cursor = 0;
	int write_index = 0;
	int duplicate_count = 0;
	while (copy_cursor < havok_collision_pair_count(*copy) && source_cursor < source->size)
	{
		s_havok_island_collision_pair const *source_pair = &source->data[source_cursor];
		s_havok_island_collision_pair const *copy_pair = &copy->data[copy_cursor];
		if (havok_pair_is_earlier(copy_pair, source_pair))
		{
			destination->data[write_index] = copy->data[copy_cursor];
			copy_cursor++;
			write_index++;
		}
		else if (havok_pair_has_same_bodies(copy->data[copy_cursor], source->data[source_cursor]))
		{
			// The duplicate source pair must have both an agent and a contact manager.
			c_havok_island_pair_agent *agent = source_pair->agent;
			c_havok_island_pair_contact_manager *manager = agent->contact_manager;
			agent->cleanup();
			manager->cleanup();
			source_cursor++;
			duplicate_count++;
		}
		else
		{
			destination->data[write_index] = source->data[source_cursor];
			source_cursor++;
			write_index++;
		}
	}
	// Only one input can still have pairs after the merge.
	destination->resize(havok_collision_pair_count(*copy) - duplicate_count + havok_collision_pair_count(*source));
	if (copy_cursor == havok_collision_pair_count(*copy))
	{
		for (; source_cursor < havok_collision_pair_count(*source); source_cursor++, write_index++)
		{
			destination->data[write_index] = source->data[source_cursor];
		}
	}
	else
	{
		for (; copy_cursor < havok_collision_pair_count(*copy); copy_cursor++, write_index++)
		{
			destination->data[write_index] = copy->data[copy_cursor];
		}
	}
}

struct s_havok_merged_body
{
	char fields_before_island[0x44];
	c_havok_body_group_merge_view *island;
	char material_and_deactivator[0x58 - 0x48];
	long index;
};

struct s_havok_merged_action
{
	char action_fields_before_owner[0x10];
	c_havok_body_group_merge_view *island;
};

struct s_havok_merged_constraint
{
	char constraint_fields_before_owner[0x14];
	c_havok_body_group_merge_view *island;
};

struct s_havok_deferred_pair
{
	void *first_endpoint_address;
	long second_endpoint_address;
};

HAVOK_GROWABLE_ARRAY(s_havok_merged_bodies, s_havok_merged_body *);
HAVOK_GROWABLE_ARRAY(s_havok_merged_actions, s_havok_merged_action *);
HAVOK_GROWABLE_ARRAY(s_havok_merged_constraints, s_havok_merged_constraint *);
HAVOK_GROWABLE_ARRAY(s_havok_deferred_pairs, s_havok_deferred_pair);

// This view of c_havok_body_group exposes the deleting destructor to match the original's code.
class c_havok_body_group_merge_view
{
public:
	// Destroy the island and free its storage if the caller sets the free flag.
	// The caller invokes the deleting destructor without a null check.
	virtual void destroy(unsigned int flags) {}

	long size_and_reference_count;
	long maximum_term_bytes;
	long term_bytes;
	long operation_bytes;
	long motion_state_bytes;
	long result_count;
	char pair_listener_and_world[0x24 - 0x1c];
	long index;
	char needs_split_check;
	bool active;
	char sleep_and_sweep_state[0x3c - 0x2a];
	s_havok_merged_bodies bodies;
	char inline_body_storage[0x4c - 0x48];
	s_havok_merged_actions actions;
	s_havok_merged_constraints constraints;
	char inline_constraint_storage[0x68 - 0x64];
	s_havok_sorted_collision_pairs pairs;
	s_havok_deferred_pairs deferred_pairs;
	char pending_pairs_dispatch_and_cluster_state[0xae - 0x80];
	bool needs_recovery;
};
CHECK_OFFSET(c_havok_body_group_merge_view, index, 0x24);
CHECK_OFFSET(c_havok_body_group_merge_view, active, 0x29);
CHECK_OFFSET(c_havok_body_group_merge_view, bodies, 0x3c);

// Merges the second island into the first and returns the first island.
// If both arguments name the same island, it returns that island unchanged.
// Otherwise the world activates both before the transfer, removes the second
// from the active list and deletes it.
// @retail 0x30f030
void *c_havok_island_merger::havok_world_merge_islands(void *island_, void *other_)
{
	// Activation uses the body group view of these same two islands.
	c_havok_body_group_merge_view *island = (c_havok_body_group_merge_view *)island_;
	c_havok_body_group_merge_view *other = (c_havok_body_group_merge_view *)other_;
	if (island != other)
	{
		// Wake both islands and merge their sorted collision pair lists.
		if (!island->active)
		{
			((hkWorld *)this)->havok_world_activate_island((c_havok_body_group *)island);
		}
		if (!other->active)
		{
			((hkWorld *)this)->havok_world_activate_island((c_havok_body_group *)other);
		}
		havok_island_merge_pairs(&island->pairs, &other->pairs);

		// Append the second island's bodies and update their owner and index.
		int index = island->bodies.size;
		island->bodies.resize(index + other->bodies.size);
		for (int i = 0; i < other->bodies.size; i++, index++)
		{
			island->bodies.data[index] = other->bodies.data[i];
			other->bodies.data[i]->island = island;
			other->bodies.data[i]->index = index;
		}

		// Append the second island's actions and update their island pointers.
		int const first_action_index = island->actions.size;
		island->actions.resize(first_action_index + other->actions.size);
		for (int i = 0; i < other->actions.size; i++)
		{
			island->actions.data[first_action_index + i] = other->actions.data[i];
			other->actions.data[i]->island = island;
		}

		// Append the second island's constraints and update their island pointers.
		int const first_constraint_index = island->constraints.size;
		island->constraints.resize(first_constraint_index + other->constraints.size);
		for (int i = 0; i < other->constraints.size; i++)
		{
			s_havok_merged_constraint *constraint = other->constraints.data[i];
			island->constraints.data[first_constraint_index + i] = constraint;
			constraint->island = island;
		}

		// A term is a vector in a solver row. Keep the larger of the two islands'
		// maximum storage requirements for a single constraint. Add the running totals.
		island->maximum_term_bytes = island->maximum_term_bytes > other->maximum_term_bytes
			? island->maximum_term_bytes : other->maximum_term_bytes;
		island->term_bytes += other->term_bytes;
		island->operation_bytes += other->operation_bytes;
		island->result_count += other->result_count;
		island->motion_state_bytes += other->motion_state_bytes;

		// These unsorted pairs still await a broad phase. They have no agent records yet.
		int const first_pending_pair_index = island->deferred_pairs.size;
		island->deferred_pairs.resize(first_pending_pair_index + other->deferred_pairs.size);
		int destination_index = first_pending_pair_index;
		for (int i = 0; i < other->deferred_pairs.size; i++, destination_index++)
		{
			island->deferred_pairs.data[destination_index] = other->deferred_pairs.data[i];
		}

		// Remove the second island from the active list, carry over its flags and destroy it.
		active_islands.data[other->index] = active_islands.data[active_islands.size - 1];
		active_islands.data[other->index]->index = other->index;
		active_islands.size--;

		island->needs_split_check = island->needs_split_check || other->needs_split_check;
		if (other->needs_recovery)
		{
			island->needs_recovery = true;
		}
		other->destroy(k_havok_island_destructor_free_flag);
	}
	return island;
}
