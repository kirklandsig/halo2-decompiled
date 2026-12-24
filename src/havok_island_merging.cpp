// @flags /O2 /GL- /GX
// Havok (third-party physics library): two islands of a world merged into
// one: the second island's bodies, lists and counts moved into the first,
// the two islands' lists of pairs (sorted by the ids of their two bodies)
// merged with the pairs both held kept once, and the second island taken out
// of the world's active list and deleted.
#include "havok_growable_array.h"
#include "havok_stack_arrays.h"

// a body of a pair, as the pair lists sort it
struct s_havok_pair_body_id
{
	long unknown0;
	unsigned long id;

	unsigned long read_id() const { return id; }
};

// an agent of a pair; a pair both islands held calls slot 5 of its agent
// and slot 4 of the agent at +8
class c_havok_island_pair_agent
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void slot_4() {}
	virtual void slot_5() {}

	long unknown4;
	c_havok_island_pair_agent *second;
};

// a pair of an island: its two bodies, sorted by id, and its agent
struct s_havok_island_collision_pair
{
	s_havok_pair_body_id const *first;
	s_havok_pair_body_id const *second;
	c_havok_island_pair_agent *agent;
	long field_c;
};

// whether a pair sorts before another: by its first body's id, then by its
// second's
inline bool havok_pair_is_earlier(s_havok_island_collision_pair const *a, s_havok_island_collision_pair const *b)
{
	s_havok_pair_body_id const *const mine = a->first;
	s_havok_pair_body_id const *const other = b->first;
	unsigned long const id = mine->read_id();
	if (id < other->read_id())
	{
		return true;
	}
	if (a->first->read_id() == b->first->read_id())
	{
		s_havok_pair_body_id const *const second = a->second;
		s_havok_pair_body_id const *const other_second = b->second;
		return second->read_id() < other_second->read_id();
	}
	return false;
}

// whether two pairs hold the same bodies
inline bool havok_pair_has_same_bodies(s_havok_island_collision_pair const &a, s_havok_island_collision_pair const &b)
{
	return a.first->read_id() == b.first->read_id() && a.second->read_id() == b.second->read_id();
}

ELEMENTS_2D91D0(s_havok_sorted_collision_pairs, s_havok_island_collision_pair);

// the number of pairs of an array
inline long havok_collision_pair_count(s_havok_sorted_collision_pairs const &pairs)
{
	return pairs.size;
}

// the pairs of `destination` and `source` merged in order into
// `destination`; a pair both hold is kept once, and its agent in `source`
// told through its slots
// @retail 0x30ed40
static void __cdecl havok_island_merge_pairs(s_havok_sorted_collision_pairs *destination, s_havok_sorted_collision_pairs const *source)
{
	s_havok_stack_vector_buffer copy_storage(havok_collision_pair_count(*destination));
	s_havok_sorted_collision_pairs *copy = (s_havok_sorted_collision_pairs *)&copy_storage;
	copy->resize(havok_collision_pair_count(*destination));
	for (int i = 0; i < havok_collision_pair_count(*destination); i++)
	{
		copy->data[i] = destination->data[i];
	}
	destination->resize(destination->size + source->size);
	int from_source = 0;
	int copy_cursor = 0;
	int to = 0;
	int both = 0;
	while (copy_cursor < havok_collision_pair_count(*copy) && from_source < source->size)
	{
		s_havok_island_collision_pair const *b = &source->data[from_source];
		s_havok_island_collision_pair const *a = &copy->data[copy_cursor];
		if (havok_pair_is_earlier(a, b))
		{
			destination->data[to] = copy->data[copy_cursor];
			copy_cursor++;
			to++;
		}
		else if (havok_pair_has_same_bodies(copy->data[copy_cursor], source->data[from_source]))
		{
			c_havok_island_pair_agent *agent = b->agent;
			c_havok_island_pair_agent *second = agent->second;
			agent->slot_5();
			second->slot_4();
			from_source++;
			both++;
		}
		else
		{
			destination->data[to] = source->data[from_source];
			from_source++;
			to++;
		}
	}
	destination->resize(havok_collision_pair_count(*copy) - both + havok_collision_pair_count(*source));
	if (copy_cursor == havok_collision_pair_count(*copy))
	{
		for (; from_source < havok_collision_pair_count(*source); from_source++, to++)
		{
			destination->data[to] = source->data[from_source];
		}
	}
	else
	{
		for (; copy_cursor < havok_collision_pair_count(*copy); copy_cursor++, to++)
		{
			destination->data[to] = copy->data[copy_cursor];
		}
	}
}

class c_havok_body_group;

// a body of an island: its island and its index in the island's list
struct s_havok_merged_body
{
	char unknown0[0x44];
	c_havok_body_group *island;
	char unknown48[0x58 - 0x48];
	long index;
};

struct s_havok_merged_action
{
	char unknown0[0x10];
	c_havok_body_group *island;
};

struct s_havok_merged_constraint
{
	char unknown0[0x14];
	c_havok_body_group *island;
};

struct s_havok_deferred_pair
{
	void *first;
	long second;
};

ELEMENTS_2D91D0(s_havok_merged_bodies, s_havok_merged_body *);
ELEMENTS_2D91D0(s_havok_merged_actions, s_havok_merged_action *);
ELEMENTS_2D91D0(s_havok_merged_constraints, s_havok_merged_constraint *);
ELEMENTS_2D91D0(s_havok_deferred_pairs, s_havok_deferred_pair);

class c_havok_body_group
{
public:
	// the deleting destructor, first in the vtable, called without the null
	// test `delete` adds
	virtual void destroy(unsigned int flags) {}

	long unknown4;
	long maximum_term_bytes;
	long term_bytes;
	long operation_bytes;
	long body_bytes;
	long result_count;
	char unknown1c[0x24 - 0x1c];
	long index;
	char needs_split;
	bool active;
	char unknown2a[0x3c - 0x2a];
	s_havok_merged_bodies bodies;
	char unknown48[0x4c - 0x48];
	s_havok_merged_actions actions;
	s_havok_merged_constraints constraints;
	char unknown64[0x68 - 0x64];
	s_havok_sorted_collision_pairs pairs;
	s_havok_deferred_pairs values;
	char unknown80[0xae - 0x80];
	bool needs_recovery;
};

ELEMENTS_2D91D0(s_havok_active_island_list, c_havok_body_group *);

// the world, as havok_world_activate_island sees it
class hkWorld
{
public:
	void havok_world_activate_island(c_havok_body_group *island);
};

// the world
class c_havok_island_merger
{
public:
	char unknown0[8];
	s_havok_active_island_list active_islands;

	void *havok_world_merge_islands(void *island, void *other);
};

// `other` merged into `island`, both made active first; `other` is deleted
// @retail 0x30f030
void *c_havok_island_merger::havok_world_merge_islands(void *island_, void *other_)
{
	c_havok_body_group *island = (c_havok_body_group *)island_;
	c_havok_body_group *other = (c_havok_body_group *)other_;
	if (island != other)
	{
		if (!island->active)
		{
			((hkWorld *)this)->havok_world_activate_island(island);
		}
		if (!other->active)
		{
			((hkWorld *)this)->havok_world_activate_island(other);
		}
		havok_island_merge_pairs(&island->pairs, &other->pairs);

		int index = island->bodies.size;
		island->bodies.resize(index + other->bodies.size);
		for (int i = 0; i < other->bodies.size; i++, index++)
		{
			island->bodies.data[index] = other->bodies.data[i];
			other->bodies.data[i]->island = island;
			other->bodies.data[i]->index = index;
		}

		int const first_4c = island->actions.size;
		island->actions.resize(first_4c + other->actions.size);
		for (int i = 0; i < other->actions.size; i++)
		{
			island->actions.data[first_4c + i] = other->actions.data[i];
			other->actions.data[i]->island = island;
		}

		int const first_58 = island->constraints.size;
		island->constraints.resize(first_58 + other->constraints.size);
		for (int i = 0; i < other->constraints.size; i++)
		{
			s_havok_merged_constraint *entry = other->constraints.data[i];
			island->constraints.data[first_58 + i] = entry;
			entry->island = island;
		}

		island->maximum_term_bytes = island->maximum_term_bytes > other->maximum_term_bytes ? island->maximum_term_bytes : other->maximum_term_bytes;
		island->term_bytes += other->term_bytes;
		island->operation_bytes += other->operation_bytes;
		island->result_count += other->result_count;
		island->body_bytes += other->body_bytes;

		int const first_value = island->values.size;
		island->values.resize(first_value + other->values.size);
		int destination_index = first_value;
		for (int i = 0; i < other->values.size; i++, destination_index++)
		{
			island->values.data[destination_index] = other->values.data[i];
		}

		active_islands.data[other->index] = active_islands.data[active_islands.size - 1];
		active_islands.data[other->index]->index = other->index;
		active_islands.size--;

		island->needs_split = island->needs_split || other->needs_split;
		if (other->needs_recovery)
		{
			island->needs_recovery = true;
		}
		other->destroy(1);
	}
	return island;
}
