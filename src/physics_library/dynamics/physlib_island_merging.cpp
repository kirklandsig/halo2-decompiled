// @flags /O2 /GL- /GX
// physlib_world_merge_islands at the end of the file joins two islands into one. An island is a group of bodies that
// the solver advances together.
// The first island takes over the second one's bodies, actions and constraints. Actions run on bodies each step.
// Constraints include joints and contacts. It also takes over the second one's pending overlaps and its totals of
// solver storage. physlib_island_merge_pairs sorts the second one's collision pairs into the first one's list, by the
// IDs of the two bodies.
// Two requests pass on as well. One is to check the island for disconnected groups. The other is to recover it:
// physlib_recover_pending_islands then requests the deletion of selected objects of the island. On a distributed
// client, it gives selected objects linked to a simulation entity fixed motion instead.
// Overflow memory is extra memory that physics borrows when its main pool runs short. The game asks for recovery if
// the amount in use changes while it finds an island's collisions or merges it. The amount covers both overflow
// pools, not just what one island uses.
#include "physlib_growable_array.h"
#include "physlib_stack_arrays.h"
#include "physlib_island_membership.h"
#include "physlib_components.h"
#include "physlib_reference.h"

// One end of a collision pair. These two words lie inside the collision record of a body or query volume: the index
// of its bounding box in the sweep and the ID that sorts the pairs.
struct s_physlib_pair_body_id
{
	long sweep_box_index;
	unsigned long id;

	unsigned long read_id() const { return id; }
};

// The start of a contact manager's virtual table. The merge calls only cleanup.
class c_physlib_island_pair_contact_manager
{
public:
	virtual void destructor_slot() {}
	virtual void add_contact_slot() {}
	virtual void remove_contact_slot() {}
	virtual void contacts_processed_slot() {}
	virtual void cleanup() {}
};

// The collision agent of a pair with its virtual table. The merge calls only cleanup, then that of its manager.
class c_physlib_island_pair_agent
{
public:
	virtual void destructor_slot() {}
	virtual void penetration_query_slot() {}
	virtual void closest_points_query_slot() {}
	virtual void linear_cast_slot() {}
	virtual void process_collision_slot() {}
	virtual void cleanup() {}

	long size_and_reference_count;
	c_physlib_island_pair_contact_manager *contact_manager;
};

// Two bodies whose bounding boxes overlap, as s_physlib_island_agent_entry in physlib_simulation_island.h has them.
// The agent finds the contacts of the two shapes. Its manager tracks them between steps, except for the world's
// shared manager for bodies that ignore contacts, which discards them.
// A pair can have no agent. Insertion then leaves search_step unset. In the contact time search, a nonnegative
// search_step counts the increments added to the base tolerance for the initial test. That test can change it.
// A negative value skips the search for a time when the contacts meet the separation tolerance.
struct s_physlib_island_collision_pair
{
	s_physlib_pair_body_id const *first;
	s_physlib_pair_body_id const *second;
	c_physlib_island_pair_agent *agent;
	long search_step;
};

// Returns true if the left pair comes before the right pair in ID order.
// The first endpoint's ID decides the order. The second endpoint's ID breaks ties.
inline bool physlib_pair_is_earlier(s_physlib_island_collision_pair const *left,
	s_physlib_island_collision_pair const *right)
{
	s_physlib_pair_body_id const *const left_first = left->first;
	s_physlib_pair_body_id const *const right_first = right->first;
	unsigned long const left_first_id = left_first->read_id();
	if (left_first_id < right_first->read_id())
	{
		return true;
	}
	if (left->first->read_id() == right->first->read_id())
	{
		s_physlib_pair_body_id const *const left_second = left->second;
		s_physlib_pair_body_id const *const right_second = right->second;
		return left_second->read_id() < right_second->read_id();
	}
	return false;
}

// Returns true if both pairs join the same two bodies. Each pair has the smaller ID first.
inline bool physlib_pair_has_same_bodies(s_physlib_island_collision_pair const &left, s_physlib_island_collision_pair const &right)
{
	return left.first->read_id() == right.first->read_id() && left.second->read_id() == right.second->read_id();
}

PHYSLIB_GROWABLE_ARRAY(s_physlib_sorted_collision_pairs, s_physlib_island_collision_pair);

// Returns the number of pairs in the list.
inline long physlib_collision_pair_count(s_physlib_sorted_collision_pairs const &pairs)
{
	return pairs.size;
}

// Merges the source's sorted pairs into the destination's list, which stays sorted.
// If both lists hold a pair of the same two bodies, the destination's stays. The source's agent and contact manager
// get a call to cleanup. The shared manager that ignores contacts does nothing there and lives on.
// @retail 0x30ed40
static void __cdecl physlib_island_merge_pairs(s_physlib_sorted_collision_pairs *destination, s_physlib_sorted_collision_pairs const *source)
{
	// The merge writes over the destination's pairs, so it reads them from a copy on the scratch stack.
	s_physlib_stack_vector_buffer copy_storage(physlib_collision_pair_count(*destination));
	// Each stack vector has room for one 16-byte collision record.
	s_physlib_sorted_collision_pairs *copy = (s_physlib_sorted_collision_pairs *)&copy_storage;
	copy->resize(physlib_collision_pair_count(*destination));
	for (int i = 0; i < physlib_collision_pair_count(*destination); i++)
	{
		copy->data[i] = destination->data[i];
	}
	destination->resize(destination->size + source->size);
	int source_cursor = 0;
	int copy_cursor = 0;
	int write_index = 0;
	int duplicate_count = 0;
	while (copy_cursor < physlib_collision_pair_count(*copy) && source_cursor < source->size)
	{
		s_physlib_island_collision_pair const *source_pair = &source->data[source_cursor];
		s_physlib_island_collision_pair const *copy_pair = &copy->data[copy_cursor];
		if (physlib_pair_is_earlier(copy_pair, source_pair))
		{
			destination->data[write_index] = copy->data[copy_cursor];
			copy_cursor++;
			write_index++;
		}
		else if (physlib_pair_has_same_bodies(copy->data[copy_cursor], source->data[source_cursor]))
		{
			// The duplicate source pair must have both an agent and a contact manager. Only the source moves on.
			// The destination's pair is written on a later pass.
			c_physlib_island_pair_agent *agent = source_pair->agent;
			c_physlib_island_pair_contact_manager *manager = agent->contact_manager;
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
	destination->resize(physlib_collision_pair_count(*copy) - duplicate_count + physlib_collision_pair_count(*source));
	if (copy_cursor == physlib_collision_pair_count(*copy))
	{
		for (; source_cursor < physlib_collision_pair_count(*source); source_cursor++, write_index++)
		{
			destination->data[write_index] = source->data[source_cursor];
		}
	}
	else
	{
		for (; copy_cursor < physlib_collision_pair_count(*copy); copy_cursor++, write_index++)
		{
			destination->data[write_index] = copy->data[copy_cursor];
		}
	}
}

// The parts of a body, an action and a constraint that the merge changes: the island each belongs to, and the body's
// place in that island's list.
struct s_physlib_merged_body
{
	char fields_before_island[0x44];
	c_physlib_body_group_merge_view *island;
	char material_and_deactivator[0x58 - 0x48];
	long index;
};

struct s_physlib_merged_action
{
	char action_fields_before_owner[0x10];
	c_physlib_body_group_merge_view *island;
};

struct s_physlib_merged_constraint
{
	char constraint_fields_before_owner[0x14];
	c_physlib_body_group_merge_view *island;
};

// An overlap that waits for the next sweep: the two addresses of s_physlib_overlap_pair. The merge only copies it.
struct s_physlib_deferred_pair
{
	void *first_endpoint_address;
	long second_endpoint_address;
};

PHYSLIB_GROWABLE_ARRAY(s_physlib_merged_bodies, s_physlib_merged_body *);
PHYSLIB_GROWABLE_ARRAY(s_physlib_merged_actions, s_physlib_merged_action *);
PHYSLIB_GROWABLE_ARRAY(s_physlib_merged_constraints, s_physlib_merged_constraint *);
PHYSLIB_GROWABLE_ARRAY(s_physlib_deferred_pairs, s_physlib_deferred_pair);

// The island as the merge sees it. This view of c_physlib_body_group names the lists and totals that move, and it
// exposes the deleting destructor to match the original's code.
class c_physlib_body_group_merge_view
{
public:
	// Destroys the island. k_physlib_destroy_free_storage_flag also frees its storage. Unlike delete, a call has no
	// null check.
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
	s_physlib_merged_bodies bodies;
	char inline_body_storage[0x4c - 0x48];
	s_physlib_merged_actions actions;
	s_physlib_merged_constraints constraints;
	char inline_constraint_storage[0x68 - 0x64];
	s_physlib_sorted_collision_pairs pairs;
	s_physlib_deferred_pairs deferred_pairs;
	char pending_pairs_dispatch_and_cluster_state[0xae - 0x80];
	bool needs_recovery;
};
CHECK_OFFSET(c_physlib_body_group_merge_view, index, 0x24);
CHECK_OFFSET(c_physlib_body_group_merge_view, active, 0x29);
CHECK_OFFSET(c_physlib_body_group_merge_view, bodies, 0x3c);

// Merges the second island into the first and returns the first. Identical arguments change nothing.
// Otherwise the world wakes any sleeping island before the transfer, removes the second island
// from the active list and deletes it.
// @retail 0x30f030
void *c_physlib_island_merger::physlib_world_merge_islands(void *island_, void *other_)
{
	// Activation uses the body group view of these same two islands.
	c_physlib_body_group_merge_view *island = (c_physlib_body_group_merge_view *)island_;
	c_physlib_body_group_merge_view *other = (c_physlib_body_group_merge_view *)other_;
	if (island != other)
	{
		// Wake sleeping islands and merge their sorted collision pairs.
		if (!island->active)
		{
			((c_physlib_game_world *)this)->physlib_world_activate_island((c_physlib_body_group *)island);
		}
		if (!other->active)
		{
			((c_physlib_game_world *)this)->physlib_world_activate_island((c_physlib_body_group *)other);
		}
		physlib_island_merge_pairs(&island->pairs, &other->pairs);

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
			s_physlib_merged_constraint *constraint = other->constraints.data[i];
			island->constraints.data[first_constraint_index + i] = constraint;
			constraint->island = island;
		}

		// Combine the solver storage. A term is a vector in a solver row. maximum_term_bytes keeps the largest
		// request from any constraint when it joins or changes, even if it has left since. The larger maximum stays.
		// The others are current totals and add up.
		island->maximum_term_bytes = island->maximum_term_bytes > other->maximum_term_bytes
			? island->maximum_term_bytes : other->maximum_term_bytes;
		island->term_bytes += other->term_bytes;
		island->operation_bytes += other->operation_bytes;
		island->result_count += other->result_count;
		island->motion_state_bytes += other->motion_state_bytes;

		// Append the second island's unsorted overlaps. Other islands found and queued them there. The next bounding
		// box sweep of the island adds them to the overlaps it finds itself. Until then they have no agents.
		int const first_pending_pair_index = island->deferred_pairs.size;
		island->deferred_pairs.resize(first_pending_pair_index + other->deferred_pairs.size);
		int destination_index = first_pending_pair_index;
		for (int i = 0; i < other->deferred_pairs.size; i++, destination_index++)
		{
			island->deferred_pairs.data[destination_index] = other->deferred_pairs.data[i];
		}

		// Take the second island out of the active list. The last island fills the gap.
		active_islands.data[other->index] = active_islands.data[active_islands.size - 1];
		active_islands.data[other->index]->index = other->index;
		active_islands.size--;

		// Only the split and recovery requests pass on. The second island's sleep timers and the rest of its state
		// go with it.
		island->needs_split_check = island->needs_split_check || other->needs_split_check;
		if (other->needs_recovery)
		{
			island->needs_recovery = true;
		}
		other->destroy(k_physlib_destroy_free_storage_flag);
	}
	return island;
}
