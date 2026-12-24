// @flags /O2 /GL- /GX
// Havok (third-party physics library): splitting a world's islands. An island
// with no bodies left is removed; one marked for checking has its bodies
// sorted into the groups their joins connect, and every group after the
// first moves to a new island with its bodies, the actions and joins that
// reach it and the linked pairs that touch it.
#include "havok_growable_array.h"
#include "havok_stack_arrays.h"
#include "havok_island_groups.h"
#include "havok_simulation_island.h"

// an array of 4-byte values whose storage comes from the allocator's stack
// area (its constructor and destructor are in havok_axis_sweep.cpp)
struct s_havok_long_array
{
	long *data;
	long size;
	unsigned long capacity_and_flags;

	s_havok_long_array() : data(0), size(0), capacity_and_flags(0x80000000) {}
	~s_havok_long_array()
	{
		if ((capacity_and_flags & 0x80000000) == 0)
		{
			g_havok_block_allocator->release_block(data, (capacity_and_flags & 0x7fffffff) * sizeof(long), 0x12);
		}
	}
};

struct s_havok_stack_long_array : s_havok_long_array
{
	long *stack_block;
	long stack_capacity;

	s_havok_stack_long_array(long capacity);
	~s_havok_stack_long_array();
};

struct s_havok_body_connection_list;

class c_havok_island_connectivity
{
public:
	void havok_island_list_connected_bodies(s_havok_body_connection_list *pairs) const;
};

class c_havok_split_island;

// what a body holds that says how much it adds to its island
class c_havok_motion_output_size
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void slot_4() {}
	virtual long slot_5() { return 0; }
};

struct s_havok_island_member
{
	char unknown0[0x3c];
	c_havok_motion_output_size *shape;
	char unknown40[4];
	c_havok_split_island *island;
	char unknown48[0x58 - 0x48];
	long index;
};

ELEMENTS_2D91D0(s_havok_island_bodies, s_havok_island_member *);

// a list of bodies with room for sixteen inside it
struct s_havok_action_body_list
{
	s_havok_island_member **data;
	long size;
	unsigned long capacity_and_flags;

	s_havok_action_body_list() : data(0), size(0), capacity_and_flags(0x80000000) {}
	~s_havok_action_body_list()
	{
		if ((capacity_and_flags & 0x80000000) == 0)
		{
			g_havok_block_allocator->release_block(data, (capacity_and_flags & 0x7fffffff) * sizeof(s_havok_island_member *), 0x12);
		}
	}
};

struct s_havok_inline_body_list : s_havok_action_body_list
{
	s_havok_island_member *storage[16];

	s_havok_inline_body_list()
	{
		data = storage;
		size = 0;
		capacity_and_flags = 16 | 0x80000000;
	}
};

// an action on bodies: it lists them, and is kept by the island of the first
// one still in an island
class c_havok_island_action
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void slot_4() {}
	virtual void slot_5() {}
	virtual void list_bodies(s_havok_action_body_list *bodies) {}

	char unknown4[0xc];
	c_havok_split_island *island;
};

ELEMENTS_2D91D0(s_havok_island_actions, c_havok_island_action *);

// what a join hands its islands when it moves
struct s_havok_constraint_move_info
{
	long values[4];
};

// a join between two bodies
class c_havok_island_constraint
{
public:
	virtual void slot_0() {}
	virtual void slot_1() {}
	virtual void slot_2() {}
	virtual void slot_3() {}
	virtual void slot_4() {}
	virtual void slot_5() {}
	virtual void slot_6() {}
	virtual void slot_7() {}
	virtual void slot_8() {}
	virtual void slot_9() {}
	virtual void fill_move_info(s_havok_constraint_move_info *info) {}

	char unknown4[8];
	s_havok_island_member *first;
	s_havok_island_member *second;
	c_havok_split_island *island;
};

ELEMENTS_2D91D0(s_havok_island_constraints, c_havok_island_constraint *);

// a linked pair's side: a part 0x10 into the object that holds the body
struct s_havok_collidable_prefix
{
	char unknown0[0x10];
};

struct s_havok_link_endpoint
{
	char unknown0[0x10];
};

struct s_havok_linked_collidable : s_havok_collidable_prefix, s_havok_link_endpoint
{
	s_havok_island_member *body;
};

struct s_havok_island_link
{
	s_havok_link_endpoint *first;
	s_havok_link_endpoint *second;
	long field_8;
	long field_c;
};

ELEMENTS_2D91D0_ALIGNED(s_havok_island_links, s_havok_island_link);

class c_havok_split_island
{
public:
	virtual ~c_havok_split_island() {}
	virtual void slot_1() {}
	virtual void join_added(c_havok_island_constraint *join, s_havok_constraint_move_info *info) {}
	virtual void join_removed(c_havok_island_constraint *join, s_havok_constraint_move_info *info) {}

	char unknown4[0x10];
	long weight;
	char unknown18[0x24 - 0x18];
	long index;
	bool needs_split;
	char unknown29[0x30 - 0x29];
	char can_add_pairs_directly;
	char unknown31[0x3c - 0x31];
	s_havok_island_bodies bodies;
	char unknown48[4];
	s_havok_island_actions actions;
	s_havok_island_constraints joins;
	char unknown64[4];
	s_havok_island_links links;
	char unknown74[0xae - 0x74];
	char needs_recovery;

	// whether the island was taken out of its world
	bool taken_out_of_world() const
	{
		bool const taken = index == -1;
		return taken;
	}
};

ELEMENTS_2D91D0(s_havok_island_pointer_array, c_havok_split_island *);

class c_havok_world_stepper
{
public:
	char unknown0[8];
	s_havok_island_pointer_array islands;

	void havok_world_split_disconnected_islands();
	void havok_world_split_island(c_havok_split_island *island);
};



// an island's pairs: room for four for each action, one for each join and link
struct s_havok_island_body_pairs : s_havok_stack_pair_array
{
	s_havok_island_body_pairs(long links, long joins, long actions) : s_havok_stack_pair_array(actions * 4 + joins + links) {}
};

inline long havok_island_array_capacity(s_havok_island_pointer_array const &list)
{
	return list.capacity_and_flags & 0x7fffffff;
}

inline long havok_island_list_size(s_havok_island_pointer_array const &list)
{
	return list.size;
}

static __forceinline void havok_world_append_island(s_havok_island_pointer_array &list, c_havok_split_island *value)
{
	if (havok_island_list_size(list) == havok_island_array_capacity(list))
	{
		havok_array_double_capacity(&list, sizeof(c_havok_split_island *));
	}
	list.data[list.size] = value;
	list.size++;
}

// whether the grouping left every body in one group, as a stored flag
static __forceinline bool havok_island_is_connected(c_havok_island_union_find const &grouping)
{
	long const count = grouping.parents->size;
	bool const single = ((long *)grouping.parents->data)[0] == -count;
	return single;
}

// the island of the body a linked pair's side belongs to
static __forceinline s_havok_island_member *havok_link_get_body(s_havok_link_endpoint *side)
{
	char *address = (char *)side;
	address -= sizeof(s_havok_collidable_prefix);
	return ((s_havok_linked_collidable *)address)->body;
}

static __forceinline void havok_island_set_index(c_havok_split_island *island, long index)
{
	island->index = index;
}

// slot `index` of an island list's data given the element at `last`
static __forceinline void havok_island_fill_vacancy(c_havok_split_island **const &data, long last, long index)
{
	data[index] = data[last];
}

// the number of bodies in an island
static __forceinline long havok_island_body_count(c_havok_split_island const *island)
{
	return island->bodies.size;
}

// an island's action at `index`
static __forceinline c_havok_island_action *havok_island_get_action(c_havok_split_island const *island, long index)
{
	return island->actions.data[index];
}

// the number of joins in a list
inline long havok_island_list_size(s_havok_island_constraints const &list)
{
	return list.size;
}

// the second body of a join
static __forceinline s_havok_island_member *havok_constraint_second_body(c_havok_island_constraint const *join)
{
	return join->second;
}

// the first body of a join
static __forceinline s_havok_island_member *havok_constraint_first_body(c_havok_island_constraint const *join)
{
	return join->first;
}

// Deletes empty active islands and splits marked islands into connected groups of bodies and their links.
// @retail 0x30e720
void c_havok_world_stepper::havok_world_split_disconnected_islands()
{
	int original_count = islands.size;
	for (int i = original_count - 1; i >= 0; i--)
	{
		c_havok_split_island *island = islands.data[i];
		if (island->bodies.size == 0)
		{
			havok_island_fill_vacancy(islands.data, islands.size - 1, i);
			islands.data[i]->index = i;
			islands.size--;
			delete island;
		}
		else if (island->needs_split)
		{
			s_havok_island_body_pairs pairs(island->links.size, island->joins.size, island->actions.size);
			((c_havok_island_connectivity *)island)->havok_island_list_connected_bodies((s_havok_body_connection_list *)&pairs);
			s_havok_stack_long_array parents(havok_island_body_count(island));
			s_havok_stack_long_array scratch(pairs.size);
			c_havok_island_union_find grouping((s_havok_growable_array *)&parents, (s_havok_growable_array *)&scratch);
			grouping.havok_island_group_linked_bodies((s_havok_growable_array const *)&pairs, havok_island_body_count(island));
			if (!havok_island_is_connected(grouping))
			{
				s_havok_island_split_groups groups;
				grouping.havok_island_export_groups(&groups);
				for (int g = 1; g < groups.size; g++)
				{
					c_havok_split_island *created = (c_havok_split_island *)new c_havok_simulation_island((long)this);
					havok_world_append_island(islands, created);
					havok_island_set_index(created, islands.size - 1);
					created->can_add_pairs_directly = island->can_add_pairs_directly;
					s_havok_island_bodies &moved = created->bodies;
					if ((moved.capacity_and_flags & 0x7fffffff) < groups.data[g].size)
					{
						havok_array_set_capacity(&moved, groups.data[g].size, sizeof(s_havok_island_member *));
					}
					moved.resize(groups.data[g].size);
					if (island->needs_recovery)
					{
						created->needs_recovery = 1;
					}
					for (int j = 0; j < groups.data[g].size; j++)
					{
						s_havok_island_member *body = island->bodies.data[groups.data[g].data[j]];
						body->island = created;
						body->index = j;
						long weight = body->shape->slot_5();
						island->weight -= weight;
						created->weight += weight;
						created->bodies.data[j] = body;
					}
				}
				int k = 0;
				if (0 < island->bodies.size)
				{
					for (; k < island->bodies.size;)
					{
						s_havok_island_member *body = island->bodies.data[k];
						if (body->island != island)
						{
							island->bodies.remove_at(k);
						}
						else
						{
							body->index = k;
							k++;
						}
					}
				}
				for (int a = island->actions.size - 1; a >= 0; a--)
				{
					s_havok_inline_body_list listed;
					island->actions.data[a]->list_bodies(&listed);
					c_havok_split_island *owner = 0;
					int n = 0;
					if (0 < listed.size)
					{
						for (; n < listed.size; n++)
						{
							owner = listed.data[n]->island;
							if (!owner->taken_out_of_world())
							{
								break;
							}
						}
					}
					havok_island_get_action(island, a)->island = owner;
					c_havok_split_island *kept_by = island->actions.data[a]->island;
					if (kept_by != island)
					{
						kept_by->actions.append_copy(island->actions[a]);
						island->actions.remove_at(a);
					}
				}
				for (int c = havok_island_list_size(island->joins) - 1; c >= 0; c--)
				{
					c_havok_split_island *owner = havok_constraint_first_body(island->joins[c])->island;
					if (owner->taken_out_of_world())
					{
						owner = havok_constraint_second_body(island->joins[c])->island;
					}
					if (owner != island)
					{
						s_havok_constraint_move_info info;
						c_havok_island_constraint *join = island->joins[c];
						island->joins.remove_at(c);
						owner->joins.append(join);
						join->island = owner;
						join->fill_move_info(&info);
						owner->join_added(join, &info);
						island->join_removed(join, &info);
					}
				}

				s_havok_island_links &links = island->links;
				long kept = 0;
				int l = 0;
				if (0 < links.size)
				{
					for (; l < links.size; l++)
					{
						s_havok_island_link &link = links.data[l];
						c_havok_split_island *owner = havok_link_get_body(link.first)->island;
						if (owner->taken_out_of_world())
						{
							owner = havok_link_get_body(links.data[l].second)->island;
						}
						if (owner != island)
						{
							owner->links.append_copy(link);
						}
						else
						{
							links.data[kept] = link;
							kept++;
						}
					}
				}
				links.resize(kept);
			}
			island->needs_split = false;
		}

	}
}
