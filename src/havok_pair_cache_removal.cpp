// @flags /O2 /GL-
// Havok (third-party physics library): removing a pair of collidables from a
// cache of pairs: from the sorted pairs still being merged, or else from the
// unsorted pairs of either collidable's island, or from the agents of an
// island, ending each agent found.

class c_havok_collision_cache_island;
class c_havok_island_pair_cache;

// a collidable: its id orders the pairs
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

// the entity a collidable belongs to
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

// a pair of collidables
struct s_havok_cached_pair_key
{
	c_havok_pair_collidable *first;
	c_havok_pair_collidable *second;
};

// a pair with the agent that handles it
struct s_havok_pair_agent_record
{
	c_havok_pair_collidable *first;
	c_havok_pair_collidable *second;
	c_havok_cached_pair_agent *agent;
	long field_c;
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

// the pairs an island keeps: its agents' records, its unsorted pairs, and
// the sorted pairs being merged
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

// whether a record comes before a pair in the order of their ids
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

// the island of a collidable's entity
inline c_havok_collision_cache_island *havok_collidable_get_island(c_havok_pair_collidable *collidable)
{
	return static_cast<c_havok_pair_entity *>(collidable)->owner->island;
}

// ends an agent, and tells its owner
inline void havok_cached_agent_end(c_havok_cached_pair_agent *agent)
{
	if (agent)
	{
		c_havok_agent_end_listener *owner = agent->owner;
		agent->end();
		owner->agent_ended();
	}
}

// Removes a collidable pair from the sorted, waiting or agent list that holds it and ends its agent.
// @retail 0x316110
void c_havok_island_pair_cache::havok_island_remove_pair(s_havok_cached_pair_key const *pair)
{
	s_havok_pair_agent_record *record = next;
	s_havok_pair_agent_record *const last = end;
	merging = true;
	while (record < end && havok_cached_pair_is_earlier(record, pair))
	{
		record++;
	}
	if (record != last && record->first->id == pair->first->id && record->second->id == pair->second->id)
	{
		while (next < record)
		{
			*written = *next;
			written++;
			next++;
		}
		{
			s_havok_pair_agent_record *found = next;
			s_havok_pair_agent_record *&ended = found;
			havok_cached_agent_end(ended->agent);
		}
		next++;
		return;
	}
	c_havok_pair_collidable *first = pair->first;
	c_havok_pair_collidable *const &second = pair->second;
	{
		c_havok_collidable_island_link *owner = static_cast<c_havok_pair_entity *>(first)->owner;
		c_havok_collidable_island_link *&held = owner;
		s_havok_pending_pair_list &pairs = held->island->pairs;
		for (int i = 0; i < pairs.size; i++)
		{
			s_havok_cached_pair_key const &entry = pairs.data[i];
			if (entry.first->id == first->id && entry.second->id == second->id)
			{
				pairs.size--;
				pairs.data[i] = pairs.data[pairs.size];
				return;
			}
		}
	}
	{
		s_havok_pending_pair_list &pairs = havok_collidable_get_island(second)->pairs;
		for (int i = 0; i < pairs.size; i++)
		{
			s_havok_cached_pair_key const &entry = pairs.data[i];
			if (entry.first->id == first->id && entry.second->id == second->id)
			{
				pairs.size--;
				pairs.data[i] = pairs.data[pairs.size];
				return;
			}
		}
	}
	{
		c_havok_collision_cache_island *island = havok_collidable_get_island(first);
		if (island == static_cast<c_havok_collision_cache_island *>(this))
		{
			island = havok_collidable_get_island(second);
		}
		s_havok_pair_agent_list &records = island->records;
		for (int j = 0; j < records.size; j++)
		{
			if (records.data[j].first->id == first->id && records.data[j].second->id == second->id)
			{
				havok_cached_agent_end(records.data[j].agent);
				records.size--;
				for (int k = j; k < records.size; k++)
				{
					records.data[k] = records.data[k + 1];
				}
				return;
			}
		}
	}
}
