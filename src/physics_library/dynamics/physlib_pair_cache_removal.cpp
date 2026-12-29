// @flags /O2 /GL-
// A simulation island (a group of interacting bodies) removes collision pairs as it merges its sorted agent records.
// A pair may still be waiting for an agent on either body's island, or the other island may hold its record.
// physlib_island_remove_pair below checks the sorted records first, then the queues on a miss, then the
// records of the other body's island.

#include "physlib_simulation_island.h"

class c_physlib_collision_cache_island;

// The pair list points to the bounding box index and ID inside each collidable object.
class c_physlib_pair_endpoint
{
public:
	long sweep_box_index;
	unsigned long id;
};

// The body that owns a collidable. The removal needs only its island.
class c_physlib_pair_body
{
public:
	char fields_before_island[0x44];
	c_physlib_collision_cache_island *island;
};

// The part of a collidable before the endpoint that the pair list points to.
class c_physlib_pair_collidable_prefix
{
public:
	char shape_key_placement_and_parent[0x10];
};

// A collidable, the record that links a shape to the body that owns it.
class c_physlib_pair_collidable_view : public c_physlib_pair_collidable_prefix, public c_physlib_pair_endpoint
{
public:
	char type_and_collision_filter[0x20 - 0x18];
	c_physlib_pair_body *owner;
};

// The start of a contact manager's virtual table, as in c_physlib_simple_contact_manager.
class c_physlib_cached_pair_contact_manager
{
public:
	virtual void destructor_slot() {}
	virtual void add_slot() {}
	virtual void remove_slot() {}
	virtual void processed_slot() {}
	virtual void cleanup() {}
};

// The start of a collision agent's virtual table, as in c_shape_pair_queries.
class c_physlib_cached_pair_agent
{
public:
	virtual void destructor_slot() {}
	virtual void get_penetrations_slot() {}
	virtual void get_closest_points_slot() {}
	virtual void cast_pair_slot() {}
	virtual void process_contacts_slot() {}
	virtual void cleanup() {}

	unsigned short size_and_flags;
	unsigned short reference_count;
	c_physlib_cached_pair_contact_manager *contact_manager;
};

// The pair to remove, by the endpoints of its two collidables.
struct s_physlib_cached_pair_key
{
	c_physlib_pair_endpoint *first;
	c_physlib_pair_endpoint *second;
};

// This view of s_physlib_island_agent_entry in physlib_simulation_island.h has typed pointers.
struct s_physlib_pair_agent_record
{
	c_physlib_pair_endpoint *first;
	c_physlib_pair_endpoint *second;
	c_physlib_cached_pair_agent *agent;
	long search_step;
};

// The part of an island before its pair listener.
class c_physlib_pair_island_prefix
{
public:
	char solver_usage[sizeof(c_physlib_island_solver_usage)];
};

// The island from its start. The removal is a method of its second base, the pair listener.
class c_physlib_collision_cache_island : public c_physlib_pair_island_prefix, public c_physlib_island_pair_cache
{
};

// Returns true if the cached record comes before the pair being removed.
// The merge orders pairs by the first collidable's ID and breaks ties with the second ID.
inline bool physlib_cached_pair_is_earlier(s_physlib_pair_agent_record const *record,
	s_physlib_cached_pair_key const *pair)
{
	if (record->first->id < pair->first->id)
	{
		return true;
	}
	if (record->first->id != pair->first->id)
	{
		return false;
	}
	return record->second->id < pair->second->id;
}

// Finds the island through the object that contains this endpoint.
inline c_physlib_collision_cache_island *physlib_collidable_get_island(c_physlib_pair_endpoint *endpoint)
{
	return static_cast<c_physlib_pair_collidable_view *>(endpoint)->owner->island;
}

// Cleans up the agent and then its contact manager if the agent exists.
// Save the manager first so its cleanup needs no further access to the agent.
inline void physlib_cached_agent_end(c_physlib_cached_pair_agent *agent)
{
	if (agent)
	{
		c_physlib_cached_pair_contact_manager *contact_manager = agent->contact_manager;
		agent->cleanup();
		contact_manager->cleanup();
	}
}

// Forgets a pair whose bodies no longer overlap and ends its collision agent.
// Records before the pair are copied to the output and the matching record is left out.
// The unread records run from next to end.
// If the unread records lack the pair, search the first body's pending list, then the second body's.
// Stop at the first match. If neither list has the pair, search the agent records of the other body's
// island, or of this island if both bodies belong to it.
// @retail 0x316110
void c_physlib_island_pair_cache::physlib_island_remove_pair(s_physlib_cached_pair_key const *pair)
{
	s_physlib_pair_agent_record *record = next;
	s_physlib_pair_agent_record *const past_end = end;
	// The island gets a split check, since the pair may have been all that joined two groups of bodies.
	dirty = true;
	while (record < end && physlib_cached_pair_is_earlier(record, pair))
	{
		record++;
	}
	if (record != past_end && record->first->id == pair->first->id && record->second->id == pair->second->id)
	{
		while (next < record)
		{
			*written = *next;
			written++;
			next++;
		}
		{
			s_physlib_pair_agent_record *found = next;
			// The extra references match the original's code. Advancing next without copying skips the matching record.
			s_physlib_pair_agent_record *&ended = found;
			physlib_cached_agent_end(ended->agent);
		}
		next++;
		return;
	}

	// A miss leaves next unchanged. Either island may have the pair queued for its next sweep.
	// Pending pairs are unsorted, so the last entry can fill the gap.
	c_physlib_pair_endpoint *first = pair->first;
	c_physlib_pair_endpoint *const &second = pair->second;
	{
		c_physlib_pair_body *owner = static_cast<c_physlib_pair_collidable_view *>(first)->owner;
		// held is only a second name for owner, as ended is for found above.
		c_physlib_pair_body *&held = owner;
		s_physlib_pending_pair_list &pending_pairs = held->island->pairs;
		for (int i = 0; i < pending_pairs.size; i++)
		{
			s_physlib_cached_pair_key const &entry = pending_pairs.data[i];
			if (entry.first->id == first->id && entry.second->id == second->id)
			{
				pending_pairs.size--;
				pending_pairs.data[i] = pending_pairs.data[pending_pairs.size];
				return;
			}
		}
	}
	{
		s_physlib_pending_pair_list &pending_pairs = physlib_collidable_get_island(second)->pairs;
		for (int i = 0; i < pending_pairs.size; i++)
		{
			s_physlib_cached_pair_key const &entry = pending_pairs.data[i];
			if (entry.first->id == first->id && entry.second->id == second->id)
			{
				pending_pairs.size--;
				pending_pairs.data[i] = pending_pairs.data[pending_pairs.size];
				return;
			}
		}
	}

	{
		// The other body's island can hold the record. Search that island's records, or this island's if both
		// bodies belong to it. Preserve their order.
		c_physlib_collision_cache_island *island = physlib_collidable_get_island(first);
		if (island == static_cast<c_physlib_collision_cache_island *>(this))
		{
			island = physlib_collidable_get_island(second);
		}
		s_physlib_pair_agent_list &island_records = island->records;
		for (int j = 0; j < island_records.size; j++)
		{
			if (island_records.data[j].first->id == first->id && island_records.data[j].second->id == second->id)
			{
				physlib_cached_agent_end(island_records.data[j].agent);
				island_records.size--;
				for (int k = j; k < island_records.size; k++)
				{
					island_records.data[k] = island_records.data[k + 1];
				}
				return;
			}
		}
	}
}
