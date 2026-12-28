/* The island splitter collects links between movable bodies from actions, constraints
   and overlapping pairs. It uses a parent table to group connected bodies. Each root
   stores the negative of its group size. The exported groups own separate lists of
   body indices. */

#ifndef HAVOK_ISLAND_GROUPS_H
#define HAVOK_ISLAND_GROUPS_H
#include "havok_growable_array.h"
#include "layout_checks.h"

/* During export, written counts the indices already filled out of the group's full size. */
struct s_havok_island_group_members
{
	long *data;
	long size;
	long written;
};

/* The splitter appends one entry per connected group. The array owns only the group records. */
struct s_havok_island_group_array
{
	s_havok_island_group_members *data;
	long size;
	unsigned long capacity_and_flags;

	s_havok_island_group_array() : data(0), size(0), capacity_and_flags(k_havok_array_unowned_flag) {}
	~s_havok_island_group_array()
	{
		if ((capacity_and_flags & k_havok_array_unowned_flag) == 0)
		{
			g_havok_block_allocator->release_block(data,
				(capacity_and_flags & k_havok_array_capacity_mask) * sizeof(s_havok_island_group_members),
				k_havok_array_block_tag);
		}
	}
};

/* Destroying the group list also frees each group's body indices. */
struct s_havok_island_split_groups : s_havok_island_group_array
{
	s_havok_island_split_groups() {}
	~s_havok_island_split_groups();
};

/* The splitter supplies both work arrays. Each body has an entry in parents containing
   its parent index or, for a root, the negative group size. Scratch holds one root index per pair. */
class c_havok_island_union_find
{
public:
	s_havok_growable_array *parents;
	s_havok_growable_array *scratch;
	long group_count; /* Unset until grouping sets it to zero. The exported array holds the actual count. */

	c_havok_island_union_find(s_havok_growable_array *parents_, s_havok_growable_array *scratch_);
	__declspec(noinline) ~c_havok_island_union_find();

	/* Join the groups containing two body indices and return the lower root index. */
	long join(long first, long second);

	/* Point each nonroot body in parents directly at its final root.
	   Update each pair's root index in scratch. Roots keep their negative sizes. */
	void compress_paths();

	/* Group the body_count bodies by their direct and indirect links.
	   Start with each body in its own group.
	   Each pair contains two long indices in the range [0, body_count). */
	void havok_island_group_linked_bodies(s_havok_growable_array const *pairs, long body_count);

	/* Append groups in root order, then clear both work arrays without releasing their storage. */
	void havok_island_export_groups(s_havok_island_split_groups *groups);

	/* Return true if the group rooted at body zero contains every body.
	   The island must contain at least one body. */
	bool single_group() const
	{
		return ((long *)parents->data)[0] == -parents->size;
	}
private:
	/* Return the root of the body at top and shorten the path to it. */
	long root(long top);
};

class c_havok_action_body_source;
struct s_havok_connectivity_constraint;
struct s_havok_island_overlap_link;
struct s_havok_body_connection_list;

/* This view of c_havok_simulation_island has the three lists that link its movable bodies: actions,
   constraints and overlapping pairs. links holds the overlapping pairs, which the whole island calls agents. */
class c_havok_island_connectivity
{
public:
	char unknown0[0x4c];
	c_havok_action_body_source **actions;
	long action_count;
	char unknown54[4];
	s_havok_connectivity_constraint **constraints;
	long constraints_used;
	char unknown60[8];
	s_havok_island_overlap_link *links;
	long link_count;

	long actions_used() const { return action_count; }
	void havok_island_list_connected_bodies(s_havok_body_connection_list *pairs) const;
};

CHECK_OFFSET(c_havok_island_connectivity, actions, 0x4c);
CHECK_OFFSET(c_havok_island_connectivity, constraints, 0x58);
CHECK_OFFSET(c_havok_island_connectivity, links, 0x68);

#endif
