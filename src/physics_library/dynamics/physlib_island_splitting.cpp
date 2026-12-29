// @flags /O2 /GL- /GX
// An island groups bodies that the solver processes together. The last function in this file,
// physlib_world_split_disconnected_islands, removes empty active islands and checks marked islands
// for disconnected bodies. Actions (per-step updates), constraints such as joints and
// overlapping pairs link movable bodies into groups.
// The first connected group stays in the original island. Each remaining group gets a new island
// with its own bodies, actions, constraints and collision pairs.
#include "physlib_growable_array.h"
#include "physlib_stack_arrays.h"
#include "physlib_sweep_search.h"
#include "physlib_island_groups.h"
#include "physlib_simulation_island.h"
#include "physlib_world_step.h"

#define k_action_inline_body_capacity 16
#define k_initial_pairs_per_action 4

class c_physlib_split_island;

// Each body reports the storage its motion needs in the solver.
class c_physlib_motion_output_size
{
public:
	virtual void destructor_slot() {}
	virtual void integrate_slot() {}
	virtual void apply_accumulated_slot() {}
	virtual void write_state_slot() {}
	virtual void read_state_slot() {}
	virtual long output_size() { return 0; }
};

// This view of a body has the fields that the split needs to move it to another island.
struct s_physlib_island_member
{
	char unknown0[0x3c];
	c_physlib_motion_output_size *motion;
	char unknown40[4];
	c_physlib_split_island *island;
	char unknown48[0x58 - 0x48];
	long index; // Its place in the island's list of bodies.
};

PHYSLIB_GROWABLE_ARRAY(s_physlib_island_bodies, s_physlib_island_member *);

struct s_physlib_action_body_list
{
	s_physlib_island_member **data;
	long size;
	unsigned long capacity_and_flags;

	s_physlib_action_body_list() : data(0), size(0), capacity_and_flags(k_physlib_array_unowned_flag) {}
	~s_physlib_action_body_list()
	{
		if ((capacity_and_flags & k_physlib_array_unowned_flag) == 0)
		{
			g_physlib_block_allocator->release_block(data,
				(capacity_and_flags & k_physlib_array_capacity_mask) * sizeof(s_physlib_island_member *),
				k_physlib_array_block_tag);
		}
	}
};

// An action can list up to sixteen bodies before the list needs a separate allocation.
struct s_physlib_inline_body_list : s_physlib_action_body_list
{
	s_physlib_island_member *storage[k_action_inline_body_capacity];

	s_physlib_inline_body_list()
	{
		data = storage;
		size = 0;
		capacity_and_flags = k_action_inline_body_capacity | k_physlib_array_unowned_flag;
	}
};

// An island runs its actions when it advances its bodies. list_bodies names the bodies of an action.
// An action with only fixed bodies joins no island when the world adds it.
// After a split the action follows the first listed body that can move. Fixed bodies belong to the
// fixed island, whose index is -1. If all listed bodies are fixed, the last one supplies the island.
// The first five slots are unused here. Only integration calls the action itself.
class c_physlib_island_action
{
public:
	virtual void destructor_slot() {}
	virtual void copy_name_slot() {}
	virtual void set_name_slot() {}
	virtual void get_type_descriptor_slot() {}
	virtual void add_referenced_object_slot() {}
	virtual void apply_action_slot() {}
	virtual void list_bodies(s_physlib_action_body_list *bodies) {}

	char unknown4[0xc];
	c_physlib_split_island *island;
};

PHYSLIB_GROWABLE_ARRAY(s_physlib_island_actions, c_physlib_island_action *);

// A constraint links two bodies and belongs to one island. info reports the solver storage it needs.
// When a constraint moves, both islands adjust their totals by the same report.
class c_physlib_island_constraint
{
public:
	virtual void destructor_slot() {}
	virtual void copy_name_slot() {}
	virtual void set_name_slot() {}
	virtual void get_type_descriptor_slot() {}
	virtual void add_referenced_object_slot() {}
	virtual void runtime_slot() {}
	virtual void result_count_slot() {}
	virtual void valid_slot() {}
	virtual void kind_slot() {}
	virtual void build_slot() {}
	virtual void info(s_physlib_constraint_info *output) {}

	char unknown4[8];
	s_physlib_island_member *first;
	s_physlib_island_member *second;
	c_physlib_split_island *island;
};

PHYSLIB_GROWABLE_ARRAY(s_physlib_island_constraints, c_physlib_island_constraint *);

// In this file a collision link is one entry in an island's list of overlapping pairs.
// A collidable holds the shape and placement of a body and points to that body.
// Each of the link's two endpoints starts 16 bytes into a collidable.
struct s_physlib_collidable_prefix
{
	char unknown0[0x10];
};

struct s_physlib_link_endpoint
{
	char unknown0[0x10];
};

struct s_physlib_linked_collidable : s_physlib_collidable_prefix, s_physlib_link_endpoint
{
	s_physlib_island_member *body;
};

struct s_physlib_island_link
{
	s_physlib_link_endpoint *first;
	s_physlib_link_endpoint *second;
	long agent;
	long search_step;
};

PHYSLIB_GROWABLE_ARRAY_ALIGNED(s_physlib_island_links, s_physlib_island_link);

// This view of c_physlib_simulation_island exposes the lists redistributed by the split.
class c_physlib_split_island
{
public:
	virtual ~c_physlib_split_island() {}
	virtual void remove_constraint_slot() {}
	virtual void add_constraint_usage(c_physlib_island_constraint *constraint, s_physlib_constraint_info *info) {}
	virtual void subtract_constraint_usage(c_physlib_island_constraint *constraint, s_physlib_constraint_info *info) {}

	char unknown4[0x10];
	long motion_state_bytes;
	char unknown18[0x24 - 0x18];
	long index;
	bool needs_split_check;
	char unknown29[0x30 - 0x29];
	char can_add_pairs_directly;
	char unknown31[0x3c - 0x31];
	s_physlib_island_bodies bodies;
	char unknown48[4];
	s_physlib_island_actions actions;
	s_physlib_island_constraints constraints;
	char unknown64[4];
	s_physlib_island_links links;
	char unknown74[0xae - 0x74];
	char needs_overflow_recovery;

	bool is_fixed_island() const
	{
		bool const fixed = index == NONE;
		return fixed;
	}
};

// The initial buffer allows four pairs per action and one per constraint or collision link.
struct s_physlib_island_body_pairs : s_physlib_stack_pair_array
{
	s_physlib_island_body_pairs(long links, long constraints, long actions)
		: s_physlib_stack_pair_array(actions * k_initial_pairs_per_action + constraints + links) {}
};

inline long physlib_island_array_capacity(s_physlib_island_pointer_array const &list)
{
	return list.capacity_and_flags & k_physlib_array_capacity_mask;
}

inline long physlib_island_list_size(s_physlib_island_pointer_array const &list)
{
	return list.size;
}

// Adds the new island to the active list, growing the list if full.
static __forceinline void physlib_world_append_island(s_physlib_island_pointer_array &list,
	c_physlib_split_island *island)
{
	if (physlib_island_list_size(list) == physlib_island_array_capacity(list))
	{
		physlib_array_double_capacity(&list, sizeof(c_physlib_split_island *));
	}
	list.data[list.size] = island;
	list.size++;
}

// Returns true if all bodies in this nonempty island belong to one connected group.
// Joining two groups always keeps the lower root index, so body zero stays a root.
// Its entry in the array of long indices holds the negative of the group size.
static __forceinline bool physlib_island_is_connected(c_physlib_island_union_find const &grouping)
{
	long const count = grouping.parents->size;
	bool const single = ((long *)grouping.parents->data)[0] == -count;
	return single;
}

// Returns the body of a link's endpoint, which lies behind a prefix at the start of its collidable.
// The prefix is taken off in bytes, to match the original's code: a cast would test for null first.
static __forceinline s_physlib_island_member *physlib_link_get_body(s_physlib_link_endpoint *side)
{
	char *address = (char *)side;
	address -= sizeof(s_physlib_collidable_prefix);
	return ((s_physlib_linked_collidable *)address)->body;
}

// The short helpers from here on each do one small thing for the split function at the end.
static __forceinline void physlib_island_set_index(c_physlib_split_island *island, long index)
{
	island->index = index;
}

// Moves the last island of the list into the slot of one that is about to go.
static __forceinline void physlib_island_fill_vacancy(c_physlib_split_island **const &islands, long last, long index)
{
	islands[index] = islands[last];
}

static __forceinline long physlib_island_body_count(c_physlib_split_island const *island)
{
	return island->bodies.size;
}

static __forceinline c_physlib_island_action *physlib_island_get_action(c_physlib_split_island const *island,
	long index)
{
	return island->actions.data[index];
}

inline long physlib_island_list_size(s_physlib_island_constraints const &list)
{
	return list.size;
}

static __forceinline s_physlib_island_member *physlib_constraint_second_body(c_physlib_island_constraint const *constraint)
{
	return constraint->second;
}

static __forceinline s_physlib_island_member *physlib_constraint_first_body(c_physlib_island_constraint const *constraint)
{
	return constraint->first;
}

// Removes empty active islands and splits marked islands whose bodies form separate groups.
// needs_split_check only asks for this check. Removing a body, action, constraint or overlap sets it. The island
// stays whole if its bodies are still linked.
// Walking the original active list backwards lets the last island fill an empty slot and
// leaves newly created islands out of this pass.
// @retail 0x30e720
void c_physlib_world_stepper::physlib_world_split_disconnected_islands()
{
	int original_count = islands.size;
	for (int island_index = original_count - 1; island_index >= 0; island_index--)
	{
		c_physlib_split_island *island = islands.data[island_index];
		// Delete empty islands and move the last active island into the vacated slot.
		if (island->bodies.size == 0)
		{
			physlib_island_fill_vacancy(islands.data, islands.size - 1, island_index);
			islands.data[island_index]->index = island_index;
			islands.size--;
			delete island;
		}
		else if (island->needs_split_check)
		{
			// Collect links between movable bodies and find connected groups.
			s_physlib_island_body_pairs pairs(island->links.size, island->constraints.size, island->actions.size);
			((c_physlib_island_connectivity *)island)->physlib_island_list_connected_bodies((s_physlib_body_connection_list *)&pairs);
			// The grouping code takes the common array headers of these stack buffers.
			s_physlib_stack_long_array parents(physlib_island_body_count(island));
			s_physlib_stack_long_array scratch(pairs.size);
			c_physlib_island_union_find grouping((s_physlib_growable_array *)&parents,
				(s_physlib_growable_array *)&scratch);
			grouping.physlib_island_group_linked_bodies((s_physlib_growable_array const *)&pairs, physlib_island_body_count(island));
			if (!physlib_island_is_connected(grouping))
			{
				s_physlib_island_split_groups groups;
				grouping.physlib_island_export_groups(&groups);
				// Leave group 0 in this island and create one new island per remaining group.
				// Move its bodies and adjust both islands' solver storage totals.
				for (int group_index = 1; group_index < groups.size; group_index++)
				{
					c_physlib_split_island *created =
						(c_physlib_split_island *)new c_physlib_simulation_island((long)this);
					physlib_world_append_island(islands, created);
					physlib_island_set_index(created, islands.size - 1);
					created->can_add_pairs_directly = island->can_add_pairs_directly;
					s_physlib_island_bodies &moved = created->bodies;
					if ((moved.capacity_and_flags & k_physlib_array_capacity_mask) < groups.data[group_index].size)
					{
						physlib_array_set_capacity(&moved, groups.data[group_index].size, sizeof(s_physlib_island_member *));
					}
					moved.resize(groups.data[group_index].size);
					if (island->needs_overflow_recovery)
					{
						created->needs_overflow_recovery = 1;
					}
					for (int member_index = 0; member_index < groups.data[group_index].size; member_index++)
					{
						s_physlib_island_member *body =
							island->bodies.data[groups.data[group_index].data[member_index]];
						body->island = created;
						body->index = member_index;
						long motion_state_bytes = body->motion->output_size();
						island->motion_state_bytes -= motion_state_bytes;
						created->motion_state_bytes += motion_state_bytes;
						created->bodies.data[member_index] = body;
					}
				}

				// The groups still refer to slots in the original array. Only now can it shrink.
				int body_index = 0;
				if (0 < island->bodies.size)
				{
					for (; body_index < island->bodies.size;)
					{
						s_physlib_island_member *body = island->bodies.data[body_index];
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
					s_physlib_inline_body_list listed;
					island->actions.data[action_index]->list_bodies(&listed);
					c_physlib_split_island *owner = 0;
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
					physlib_island_get_action(island, action_index)->island = owner;
					c_physlib_split_island *kept_by = island->actions.data[action_index]->island;
					if (kept_by != island)
					{
						kept_by->actions.append_copy(island->actions[action_index]);
						island->actions.remove_at(action_index);
					}
				}
				// Move constraints whose owner island changed and update both islands' solver usage.
				// Constraints follow the second body if the first body belongs to the fixed island (index NONE).
				for (int constraint_index = physlib_island_list_size(island->constraints) - 1; constraint_index >= 0; constraint_index--)
				{
					c_physlib_split_island *owner = physlib_constraint_first_body(island->constraints[constraint_index])->island;
					if (owner->is_fixed_island())
					{
						owner = physlib_constraint_second_body(island->constraints[constraint_index])->island;
					}
					if (owner != island)
					{
						s_physlib_constraint_info info;
						c_physlib_island_constraint *constraint = island->constraints[constraint_index];
						island->constraints.remove_at(constraint_index);
						owner->constraints.append(constraint);
						constraint->island = owner;
						constraint->info(&info);
						owner->add_constraint_usage(constraint, &info);
						island->subtract_constraint_usage(constraint, &info);
					}
				}

				// Move collision links to their owner island and compact the links that stay.
				s_physlib_island_links &links = island->links;
				long kept = 0;
				int link_index = 0;
				if (0 < links.size)
				{
					for (; link_index < links.size; link_index++)
					{
						s_physlib_island_link &link = links.data[link_index];
						c_physlib_split_island *owner = physlib_link_get_body(link.first)->island;
						if (owner->is_fixed_island())
						{
							owner = physlib_link_get_body(links.data[link_index].second)->island;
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
			island->needs_split_check = false;
		}
	}
}
