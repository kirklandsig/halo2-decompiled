// @flags /O2 /GL- /GX
// The world removes empty active islands and checks marked islands for disconnected bodies.
// The first connected group stays in the original island. Each remaining group gets a new island
// with its own bodies, actions, constraints and collision pairs.
#include "havok_growable_array.h"
#include "havok_stack_arrays.h"
#include "havok_island_groups.h"
#include "havok_simulation_island.h"

enum
{
	_havok_allocation_tag_array = 0x12,
	k_constraint_move_info_word_count = 4
};

#define k_havok_array_unowned_flag 0x80000000
#define k_havok_array_capacity_mask 0x7fffffff
#define k_action_inline_body_capacity 16
#define k_initial_pairs_per_action 4

struct s_havok_long_array
{
	long *data;
	long size;
	unsigned long capacity_and_flags;

	s_havok_long_array() : data(0), size(0), capacity_and_flags(k_havok_array_unowned_flag) {}
	~s_havok_long_array()
	{
		if ((capacity_and_flags & k_havok_array_unowned_flag) == 0)
		{
			g_havok_block_allocator->release_block(data,
				(capacity_and_flags & k_havok_array_capacity_mask) * sizeof(long), _havok_allocation_tag_array);
		}
	}
};

// The allocator's stack supplies four-byte entries. havok_axis_sweep.cpp manages the stack block.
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

// Each body reports the storage its motion needs in the solver.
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
	c_havok_motion_output_size *motion;
	char unknown40[4];
	c_havok_split_island *island;
	char unknown48[0x58 - 0x48];
	long index;
};

HAVOK_GROWABLE_ARRAY(s_havok_island_bodies, s_havok_island_member *);

struct s_havok_action_body_list
{
	s_havok_island_member **data;
	long size;
	unsigned long capacity_and_flags;

	s_havok_action_body_list() : data(0), size(0), capacity_and_flags(k_havok_array_unowned_flag) {}
	~s_havok_action_body_list()
	{
		if ((capacity_and_flags & k_havok_array_unowned_flag) == 0)
		{
			g_havok_block_allocator->release_block(data,
				(capacity_and_flags & k_havok_array_capacity_mask) * sizeof(s_havok_island_member *),
				_havok_allocation_tag_array);
		}
	}
};

// An action can list up to sixteen bodies before the list needs a separate allocation.
struct s_havok_inline_body_list : s_havok_action_body_list
{
	s_havok_island_member *storage[k_action_inline_body_capacity];

	s_havok_inline_body_list()
	{
		data = storage;
		size = 0;
		capacity_and_flags = k_action_inline_body_capacity | k_havok_array_unowned_flag;
	}
};

// An action follows the first listed body with an island index other than -1.
// If all indices are -1, the last listed body supplies the island.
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

HAVOK_GROWABLE_ARRAY(s_havok_island_actions, c_havok_island_action *);

// Both islands use the same storage requirements to adjust their totals when a constraint moves.
struct s_havok_constraint_move_info
{
	long values[k_constraint_move_info_word_count];
};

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

HAVOK_GROWABLE_ARRAY(s_havok_island_constraints, c_havok_island_constraint *);

// A pair endpoint starts 16 bytes into the collidable that points to the body.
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

HAVOK_GROWABLE_ARRAY_ALIGNED(s_havok_island_links, s_havok_island_link);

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

	bool is_fixed_island() const
	{
		bool const taken = index == NONE;
		return taken;
	}
};

HAVOK_GROWABLE_ARRAY(s_havok_island_pointer_array, c_havok_split_island *);

class c_havok_world_stepper
{
public:
	char unknown0[8];
	s_havok_island_pointer_array islands;

	void havok_world_split_disconnected_islands();
	void havok_world_split_island(c_havok_split_island *island);
};

// The initial buffer allows four pairs per action and one per constraint or collision link.
struct s_havok_island_body_pairs : s_havok_stack_pair_array
{
	s_havok_island_body_pairs(long links, long joins, long actions)
		: s_havok_stack_pair_array(actions * k_initial_pairs_per_action + joins + links) {}
};

inline long havok_island_array_capacity(s_havok_island_pointer_array const &list)
{
	return list.capacity_and_flags & k_havok_array_capacity_mask;
}

inline long havok_island_list_size(s_havok_island_pointer_array const &list)
{
	return list.size;
}

static __forceinline void havok_world_append_island(s_havok_island_pointer_array &list, c_havok_split_island *island)
{
	if (havok_island_list_size(list) == havok_island_array_capacity(list))
	{
		havok_array_double_capacity(&list, sizeof(c_havok_split_island *));
	}
	list.data[list.size] = island;
	list.size++;
}

// Body zero is a root. Its entry equals the negative body count only if every body belongs to its group.
static __forceinline bool havok_island_is_connected(c_havok_island_union_find const &grouping)
{
	long const count = grouping.parents->size;
	bool const single = ((long *)grouping.parents->data)[0] == -count;
	return single;
}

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

static __forceinline void havok_island_fill_vacancy(c_havok_split_island **const &islands, long last, long index)
{
	islands[index] = islands[last];
}

static __forceinline long havok_island_body_count(c_havok_split_island const *island)
{
	return island->bodies.size;
}

static __forceinline c_havok_island_action *havok_island_get_action(c_havok_split_island const *island, long index)
{
	return island->actions.data[index];
}

inline long havok_island_list_size(s_havok_island_constraints const &list)
{
	return list.size;
}

static __forceinline s_havok_island_member *havok_constraint_second_body(c_havok_island_constraint const *join)
{
	return join->second;
}

static __forceinline s_havok_island_member *havok_constraint_first_body(c_havok_island_constraint const *join)
{
	return join->first;
}

// Walking the original active list backwards lets the last island fill an empty slot and
// leaves newly created islands out of this pass.
// @retail 0x30e720
void c_havok_world_stepper::havok_world_split_disconnected_islands()
{
	int original_count = islands.size;
	for (int island_index = original_count - 1; island_index >= 0; island_index--)
	{
		c_havok_split_island *island = islands.data[island_index];
		// Delete empty islands and move the last active island into the vacated slot.
		if (island->bodies.size == 0)
		{
			havok_island_fill_vacancy(islands.data, islands.size - 1, island_index);
			islands.data[island_index]->index = island_index;
			islands.size--;
			delete island;
		}
		else if (island->needs_split)
		{
			// Collect links between movable bodies and find connected groups.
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
				// Leave group 0 in this island and create one new island per remaining group, moving its bodies and solver motion bytes.
				for (int group_index = 1; group_index < groups.size; group_index++)
				{
					c_havok_split_island *created = (c_havok_split_island *)new c_havok_simulation_island((long)this);
					havok_world_append_island(islands, created);
					havok_island_set_index(created, islands.size - 1);
					created->can_add_pairs_directly = island->can_add_pairs_directly;
					s_havok_island_bodies &moved = created->bodies;
					if ((moved.capacity_and_flags & k_havok_array_capacity_mask) < groups.data[group_index].size)
					{
						havok_array_set_capacity(&moved, groups.data[group_index].size, sizeof(s_havok_island_member *));
					}
					moved.resize(groups.data[group_index].size);
					if (island->needs_recovery)
					{
						created->needs_recovery = 1;
					}
					for (int member_index = 0; member_index < groups.data[group_index].size; member_index++)
					{
						s_havok_island_member *body = island->bodies.data[groups.data[group_index].data[member_index]];
						body->island = created;
						body->index = member_index;
						long motion_state_bytes = body->motion->slot_5();
						island->weight -= motion_state_bytes;
						created->weight += motion_state_bytes;
						created->bodies.data[member_index] = body;
					}
				}

				// The groups still refer to slots in the original array. Only now can it shrink.
				int body_index = 0;
				if (0 < island->bodies.size)
				{
					for (; body_index < island->bodies.size;)
					{
						s_havok_island_member *body = island->bodies.data[body_index];
						if (body->island != island)
						{
							// The last body fills this slot. Check it before advancing.
							island->bodies.remove_at(body_index);
						}
						else
						{
							body->index = body_index;
							body_index++;
						}
					}
				}

				// Each action must list at least one body. Use the first movable body's island,
				// falling back to the last body's island if all are fixed.
				for (int action_index = island->actions.size - 1; action_index >= 0; action_index--)
				{
					s_havok_inline_body_list listed;
					island->actions.data[action_index]->list_bodies(&listed);
					c_havok_split_island *owner = 0;
					int listed_index = 0;
					if (0 < listed.size)
					{
						for (; listed_index < listed.size; listed_index++)
						{
							owner = listed.data[listed_index]->island;
							if (!owner->is_fixed_island())
							{
								break;
							}
						}
					}
					havok_island_get_action(island, action_index)->island = owner;
					c_havok_split_island *kept_by = island->actions.data[action_index]->island;
					if (kept_by != island)
					{
						kept_by->actions.append_copy(island->actions[action_index]);
						island->actions.remove_at(action_index);
					}
				}
				// Move constraints whose owner island changed and update both islands' solver usage.
				// Constraints follow the second body if the first body belongs to the fixed island (index NONE).
				for (int constraint_index = havok_island_list_size(island->joins) - 1; constraint_index >= 0; constraint_index--)
				{
					c_havok_split_island *owner = havok_constraint_first_body(island->joins[constraint_index])->island;
					if (owner->is_fixed_island())
					{
						owner = havok_constraint_second_body(island->joins[constraint_index])->island;
					}
					if (owner != island)
					{
						s_havok_constraint_move_info info;
						c_havok_island_constraint *join = island->joins[constraint_index];
						island->joins.remove_at(constraint_index);
						owner->joins.append(join);
						join->island = owner;
						join->fill_move_info(&info);
						owner->join_added(join, &info);
						island->join_removed(join, &info);
					}
				}

				// Move collision links to their owner island and compact the links that stay.
				s_havok_island_links &links = island->links;
				long kept = 0;
				int link_index = 0;
				if (0 < links.size)
				{
					for (; link_index < links.size; link_index++)
					{
						s_havok_island_link &link = links.data[link_index];
						c_havok_split_island *owner = havok_link_get_body(link.first)->island;
						if (owner->is_fixed_island())
						{
							owner = havok_link_get_body(links.data[link_index].second)->island;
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
