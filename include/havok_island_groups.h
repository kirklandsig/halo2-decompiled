/* The island splitter uses a parent table to group connected bodies. Each root stores the
   negative of its group size. The exported groups own separate lists of body indices. */

#ifndef HAVOK_ISLAND_GROUPS_H
#define HAVOK_ISLAND_GROUPS_H
#include "havok_growable_array.h"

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

	s_havok_island_group_array() : data(0), size(0), capacity_and_flags(k_havok_growable_unowned_flag) {}
	~s_havok_island_group_array()
	{
		if ((capacity_and_flags & k_havok_growable_unowned_flag) == 0)
		{
			g_havok_block_allocator->release_block(data,
				(capacity_and_flags & k_havok_growable_capacity_mask) * sizeof(s_havok_island_group_members),
				k_havok_growable_array_tag);
		}
	}
};

/* Destroying the group list also frees each group's body indices. */
struct s_havok_island_split_groups : s_havok_island_group_array
{
	s_havok_island_split_groups() {}
	~s_havok_island_split_groups();
};

/* The splitter supplies both work arrays. Parents has one index per body and scratch has one root per pair. */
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

	/* Point each nonroot body and each pair directly at its final root. Roots keep their negative sizes. */
	void compress_paths();

	/* Start with body_count separate bodies. Each pair contains two long indices in the range [0, body_count). */
	void havok_island_group_linked_bodies(s_havok_growable_array const *pairs, long body_count);

	/* Append groups in root order, then clear both work arrays without releasing their storage. */
	void havok_island_export_groups(s_havok_island_split_groups *groups);

	/* For a nonempty island, test whether the group rooted at body zero contains every body. */
	bool single_group() const
	{
		return ((long *)parents->data)[0] == -parents->size;
	}
private:
	/* Return the root of the body at top and shorten the path to it. */
	long root(long top);
};

#endif
