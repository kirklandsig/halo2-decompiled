// @flags /O2 /GL-
// A simulation island removes collision pairs as it merges its sorted agent records.
// A pair may still be waiting for an agent on either body's island.

class c_havok_collision_cache_island;
class c_havok_island_pair_cache;

class c_havok_pair_collidable
{
public:
	long field_0;
	unsigned long id;
};

class c_havok_collidable_island_link
{
public:
	char unknown0[0x44];
	c_havok_collision_cache_island *island;
};

class c_havok_pair_entity_prefix
{
public:
	char unknown0[0x10];
};

class c_havok_pair_entity : public c_havok_pair_entity_prefix, public c_havok_pair_collidable
{
public:
	char unknown18[0x20 - 0x18];
	c_havok_collidable_island_link *owner;
};

class c_havok_agent_end_listener
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void agent_ended() {}
};

class c_havok_cached_pair_agent
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void slot_4() {}
	virtual void end() {}

	long field_4;
	c_havok_agent_end_listener *owner;
};

struct s_havok_cached_pair_key
{
	c_havok_pair_collidable *first;
	c_havok_pair_collidable *second;
};

struct s_havok_pair_agent_record
{
	c_havok_pair_collidable *first;
	c_havok_pair_collidable *second;
	c_havok_cached_pair_agent *agent;
	long search_step;
};

struct s_havok_pending_pair_list
{
	s_havok_cached_pair_key *data;
	int size;
};

struct s_havok_pair_agent_list
{
	s_havok_pair_agent_record *data;
	int size;
};

// During a merge, next points to the first unread record and written to the next output slot.
class c_havok_island_pair_cache
{
public:
	char unknown0[0xc];
	bool merging;
	char unknownd[0x4c - 0xd];
	s_havok_pair_agent_list records;
	char unknown54[0x58 - 0x54];
	s_havok_pending_pair_list pairs;
	char unknown60[0x80 - 0x60];
	s_havok_pair_agent_record *next;
	s_havok_pair_agent_record *end;
	s_havok_pair_agent_record *written;

	void havok_island_remove_pair(s_havok_cached_pair_key const *pair);
};

class c_havok_pair_island_prefix
{
public:
	char unknown0[0x1c];
};

class c_havok_collision_cache_island : public c_havok_pair_island_prefix, public c_havok_island_pair_cache
{
};

// The merge orders pairs by the first collidable's ID and breaks ties with the second ID.
inline bool havok_cached_pair_is_earlier(s_havok_pair_agent_record const *record, s_havok_cached_pair_key const *pair)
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

inline c_havok_collision_cache_island *havok_collidable_get_island(c_havok_pair_collidable *collidable)
{
	return static_cast<c_havok_pair_entity *>(collidable)->owner->island;
}

// Save the contact manager before ending the agent so its cleanup needs no further access to the agent.
inline void havok_cached_agent_end(c_havok_cached_pair_agent *agent)
{
	if (agent)
	{
		c_havok_agent_end_listener *owner = agent->owner;
		agent->end();
		owner->agent_ended();
	}
}

// Copy earlier records through to the output and skip the matching record, ending its agent.
// If the unread records lack the pair, check both pending lists before searching the selected island's agents.
// @retail 0x316110
void c_havok_island_pair_cache::havok_island_remove_pair(s_havok_cached_pair_key const *pair)
{
	s_havok_pair_agent_record *record = next;
	s_havok_pair_agent_record *const past_end = end;
	// This byte is the island's dirty (needs_split) flag, at offset 0x28 from the start of the island.
	merging = true;
	while (record < end && havok_cached_pair_is_earlier(record, pair))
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
			s_havok_pair_agent_record *found = next;
			// The extra references match the original's code. Advancing next alone omits it from the output.
			s_havok_pair_agent_record *&ended = found;
			havok_cached_agent_end(ended->agent);
		}
		next++;
		return;
	}

	// A miss leaves next unchanged. Either island may have the pair queued for its next sweep.
	// Pending pairs are unsorted, so the last entry can fill the gap.
	c_havok_pair_collidable *first = pair->first;
	c_havok_pair_collidable *const &second = pair->second;
	{
		c_havok_collidable_island_link *owner = static_cast<c_havok_pair_entity *>(first)->owner;
		c_havok_collidable_island_link *&held = owner;
		s_havok_pending_pair_list &pending_pairs = held->island->pairs;
		for (int i = 0; i < pending_pairs.size; i++)
		{
			s_havok_cached_pair_key const &entry = pending_pairs.data[i];
			if (entry.first->id == first->id && entry.second->id == second->id)
			{
				pending_pairs.size--;
				pending_pairs.data[i] = pending_pairs.data[pending_pairs.size];
				return;
			}
		}
	}
	{
		s_havok_pending_pair_list &pending_pairs = havok_collidable_get_island(second)->pairs;
		for (int i = 0; i < pending_pairs.size; i++)
		{
			s_havok_cached_pair_key const &entry = pending_pairs.data[i];
			if (entry.first->id == first->id && entry.second->id == second->id)
			{
				pending_pairs.size--;
				pending_pairs.data[i] = pending_pairs.data[pending_pairs.size];
				return;
			}
		}
	}
	{
		// Search the other island's records, or this island's if both bodies belong to it. Preserve their order.
		c_havok_collision_cache_island *island = havok_collidable_get_island(first);
		if (island == static_cast<c_havok_collision_cache_island *>(this))
		{
			island = havok_collidable_get_island(second);
		}
		s_havok_pair_agent_list &island_records = island->records;
		for (int j = 0; j < island_records.size; j++)
		{
			if (island_records.data[j].first->id == first->id && island_records.data[j].second->id == second->id)
			{
				havok_cached_agent_end(island_records.data[j].agent);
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
