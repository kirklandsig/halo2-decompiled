// @flags /O2 /GL-
// An island (a group of interacting bodies) keeps its overlaps in a list sorted by both object IDs.
// This file merges a new pair into the list of the current island. Each new pair can wake the other body's
// island, queue an island merge and acquire a collision agent that finds contacts between the two shapes.
// All of it happens in physlib_island_add_pair at the end of this file. It reads the old list at cursor and
// writes the merged list at out. The records above it show just the fields that it needs.

#include "physlib_components.h"
#include "physlib_dispatcher_views.h"
#include "physlib_simulation_island.h"
#include "physlib_motion_kinds.h"
#include "physlib_island_membership.h"

enum
{
	k_fixed_island_list_index = -1, // The fixed island belongs to neither the active nor the inactive list.
	k_first_contact_search_disabled = -1
};

// The start of a shape's virtual table. The merge asks only for the shape's type (e_physlib_shape_type).
class c_physlib_pair_dispatch_shape
{
public:
	virtual void destructor_slot() {}
	virtual void copy_name_slot() {}
	virtual void set_name_slot() {}
	virtual void get_type_descriptor_slot() {}
	virtual void add_referenced_object_slot() {}
	virtual long type() { return 0; }
};

// The start of a motion's virtual table. The merge asks only for the kind of motion (e_physlib_motion_kind).
class c_physlib_pair_motion_type
{
public:
	virtual void destructor_slot() {}
	virtual void integrate_slot() {}
	virtual void apply_accumulated_slot() {}
	virtual void write_state_slot() {}
	virtual void read_state_slot() {}
	virtual void output_size_slot() {}
	virtual long type() { return 0; }
};

// The pair listener follows the solver totals, as in c_physlib_simulation_island.
struct s_physlib_overlap_island_state : c_physlib_island_solver_usage, c_physlib_overlap_pair_merger
{
};
CHECK_OFFSET(s_physlib_overlap_island_state, index, 0x24);
CHECK_OFFSET(s_physlib_overlap_island_state, is_awake, 0x29);
CHECK_OFFSET(s_physlib_overlap_island_state, can_add_pairs_directly, 0x30);

// The body that owns a collidable.
struct s_physlib_overlap_pair_entity
{
	char entity_fields_before_motion[0x3c];
	c_physlib_pair_motion_type *motion;
	bool fixed;
	char bytes_before_island[0x44 - 0x41];
	s_physlib_overlap_island_state *island;
	signed char response_type; // Collision response type. It selects the contact manager factory.
};

// The first part of a collidable, up to its sort key.
struct s_physlib_overlap_shape_link
{
	c_physlib_pair_dispatch_shape *shape;
	char key_placement_and_parent[0x10 - 4];
};

// The pair list points to the sort key inside each collidable object.
struct s_physlib_overlap_sort_key
{
	long sweep_box_index;
	unsigned long id;
	char type_and_collision_filter[0x10 - 8];
};

// A collidable, the record that links a shape to the body that owns it.
struct s_physlib_overlap_collidable : s_physlib_overlap_shape_link, s_physlib_overlap_sort_key
{
	s_physlib_overlap_pair_entity *entity;
};

// The start of a contact manager's virtual table, as in c_physlib_simple_contact_manager.
class c_physlib_pair_contact_manager
{
public:
	virtual void destructor_slot() {}
	virtual void add_slot() {}
	virtual void remove_slot() {}
	virtual void processed_slot() {}
	virtual void cleanup() {}
};

// Supplies the contact manager of a pair, the object that handles its contacts.
class c_physlib_pair_manager_factory
{
public:
	virtual void destroy(unsigned int flags) {}
	virtual c_physlib_pair_contact_manager *create(s_physlib_overlap_collidable *first,
		s_physlib_overlap_collidable *second, void *collision_input) { return 0; }
};

// A collision agent, the object that finds the contacts of one pair.
struct s_physlib_overlap_agent
{
	char reference_header[sizeof(c_physlib_referenced_object)];
	long contact_manager;
};

typedef s_physlib_overlap_agent *(__cdecl *t_physlib_agent_constructor)(s_physlib_overlap_collidable *first,
	s_physlib_overlap_collidable *second, void *collision_input, c_physlib_pair_contact_manager *contact_manager);

// The collision response types select the contact manager factory. The shape types select the agent constructor.
struct s_physlib_pair_dispatch_tables
{
	char dispatcher_base[k_dispatch_base_bytes];
	c_physlib_pair_manager_factory *creators[k_dispatch_response_count][k_dispatch_response_count];
	unsigned long type_masks[k_dispatch_shape_count];
	t_physlib_agent_constructor handlers[k_dispatch_shape_count][k_dispatch_shape_count];
};

CHECK_OFFSET(s_physlib_pair_dispatch_tables, handlers, k_dispatch_handler_offset);

// The start of the world's collision input, which leads to the dispatcher.
struct s_physlib_pair_collision_input
{
	s_physlib_pair_dispatch_tables *tables;
};

// The filter selects pairs eligible for a search for a time when their contacts meet the separation tolerance.
class c_physlib_overlap_pair_filter
{
public:
	virtual void destroy(unsigned int flags) {}
	virtual c_physlib_boolean allows_contact_time_search(s_physlib_overlap_collidable *first, s_physlib_overlap_collidable *second) { return c_physlib_boolean(); }
};

// The world, as the merge reads it.
struct s_physlib_pair_filter_world
{
	char world_fields_before_filter[0x250];
	c_physlib_overlap_pair_filter *filter;
};

// The new pair, by the sort keys of its two collidables.
struct s_physlib_overlap_key_pair
{
	s_physlib_overlap_sort_key *first;
	s_physlib_overlap_sort_key *second;
};

// The merge reads the sort keys of the endpoints in s_physlib_island_agent_entry.
struct s_physlib_sorted_pair_record
{
	s_physlib_overlap_sort_key *first;
	s_physlib_overlap_sort_key *second;
	s_physlib_overlap_agent *agent;
	long search_step;
};

// Returns true if the old record comes before the incoming pair.
// Compare the first object IDs, then the second IDs if the first IDs match.
inline bool physlib_overlap_is_before_insertion(s_physlib_sorted_pair_record const *record, s_physlib_overlap_key_pair const *pair)
{
	if (pair->first->id > record->first->id)
	{
		return true;
	}
	if (record->first->id != pair->first->id)
	{
		return false;
	}
	return record->second->id < pair->second->id;
}

// Returns true if both object IDs match in the same order.
// The first object can occur in several pairs.
inline bool physlib_overlap_has_same_objects(s_physlib_sorted_pair_record const *record, s_physlib_overlap_key_pair const *pair)
{
	return record->first->id == pair->first->id && record->second->id == pair->second->id;
}

// Copies the pair together with its agent and search step.
inline void physlib_overlap_record_copy(s_physlib_sorted_pair_record &to, s_physlib_sorted_pair_record const &from)
{
	to = from;
}

// Returns the function that supplies the agent for this pair of shape types.
inline t_physlib_agent_constructor physlib_dispatcher_get_agent_constructor(s_physlib_pair_dispatch_tables const *tables,
	long first_shape_type, long second_shape_type)
{
	return tables->handlers[first_shape_type][second_shape_type];
}

// Merges a new pair into the temporary array unless the other island needs to queue it.
// The array and the incoming pairs are sorted by the first ID and then the second, so the cursor only moves forward.
// A matching record stays at the cursor so a later callback or the caller's final copy preserves its agent.
// @retail 0x316dd0
void c_physlib_overlap_pair_merger::physlib_island_add_pair(s_physlib_overlap_key_pair const *pair)
{
	// Earlier records pass straight through to the output.
	// An empty list needs no duplicate check.
	while (cursor < end && physlib_overlap_is_before_insertion(cursor, pair))
	{
		physlib_overlap_record_copy(*out, *cursor);
		out++;
		cursor++;
	}
	if (old_record_count != 0 && cursor != end && physlib_overlap_has_same_objects(cursor, pair))
	{
		return;
	}

	// Recover the enclosing collidables for dispatch. The record itself stores their sort keys.
	s_physlib_sorted_pair_record *record = out;
	s_physlib_overlap_collidable *first_collidable = static_cast<s_physlib_overlap_collidable *>(pair->first);
	s_physlib_overlap_collidable *second_collidable = static_cast<s_physlib_overlap_collidable *>(pair->second);
	record->first = first_collidable;
	record->second = second_collidable;
	s_physlib_overlap_pair_entity *first = first_collidable->entity;
	s_physlib_overlap_pair_entity *second = second_collidable->entity;

	// The listener starts 0x1c bytes into the current island. Check whether the other island
	// can accept pairs directly.
	if (first->island != second->island)
	{
		s_physlib_overlap_island_state *const current_island = static_cast<s_physlib_overlap_island_state *>(this);
		s_physlib_overlap_island_state *island = first->island == current_island ? second->island : first->island;
		// The fixed island is in no list of the world. Its index is -1, and it never wakes.
		// Activation and queuing use separate views of the same island.
		if (island->index != k_fixed_island_list_index && !island->is_awake)
		{
			((c_physlib_game_world *)world)->physlib_world_activate_island((c_physlib_body_group *)island);
		}
		// Waking an island clears can_add_pairs_directly. Its next sweep takes the queued pair.
		// Returning before out advances leaves this slot available for the next insertion.
		if (!island->can_add_pairs_directly)
		{
			((c_physlib_island_membership *)island)->physlib_island_queue_pair((s_physlib_overlap_pair const *)pair);
			return;
		}
		if (!first->fixed && !second->fixed)
		{
			((c_physlib_island_merge_queue *)world)->physlib_world_queue_island_merge((long)first, (long)second);
		}
	}

	// Create the contact manager and collision agent for the pair from the dispatch tables.
	c_physlib_pair_contact_manager *contact_manager = collision_input->tables->creators[first->response_type][second->response_type]->create(
		first_collidable, second_collidable, collision_input);
	s_physlib_pair_collision_input *input = collision_input;
	s_physlib_pair_dispatch_tables *tables = input->tables;
	long const first_shape = first_collidable->shape->type();
	long const second_shape = second_collidable->shape->type();
	s_physlib_overlap_agent *agent = physlib_dispatcher_get_agent_constructor(tables, first_shape, second_shape)(
		first_collidable, second_collidable, input, contact_manager);
	record->agent = agent;

	// search_step counts the increments added to the world's base separation tolerance for the initial test.
	// Zero starts at the base. A failed test adds one more increment before the search for a time
	// when the contacts meet the tolerance.
	// -1 disables the search but still allows contact processing.
	if (agent != 0 && agent->contact_manager != 0)
	{
		s_physlib_overlap_pair_entity *first_entity = first_collidable->entity;
		s_physlib_overlap_pair_entity *second_entity = second_collidable->entity;
		if ((first_entity->motion->type() == _physlib_motion_kind_keyframed || first_entity->fixed) &&
			(second_entity->motion->type() == _physlib_motion_kind_keyframed || second_entity->fixed))
		{
			record->search_step = k_first_contact_search_disabled;
		}
		else
		{
			record->search_step = (world->filter->allows_contact_time_search(first_collidable, second_collidable).m_bool != 0) - 1;
		}
	}
	else
	{
		record->agent = 0;
		// The manager cleans itself up if no agent takes ownership of it.
		contact_manager->cleanup();
	}
	out++;
}
