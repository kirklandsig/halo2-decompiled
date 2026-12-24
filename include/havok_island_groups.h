#ifndef JOINED_GROUPS_3720A0_H
#define JOINED_GROUPS_3720A0_H
// Havok (third-party physics library): sorting an island's bodies into the
// groups that joins connect, through a parent table (a root holds minus its
// group's size), and the list of groups that comes out.
#include "growable_array_2d91d0.h"

// an empty function; retail's linker folded the grouping's destructor into it
void callback_empty();

// one group: the indices of its bodies
struct s_havok_island_group_members
{
	long *data;
	long size;
	long written; // filled index slots while the group is exported
};

struct s_havok_island_group_array
{
	s_havok_island_group_members *data;
	long size;
	unsigned long capacity_and_flags;

	s_havok_island_group_array() : data(0), size(0), capacity_and_flags(0x80000000) {}
	~s_havok_island_group_array()
	{
		if ((capacity_and_flags & 0x80000000) == 0)
		{
			g_havok_block_allocator->release_block(data, (capacity_and_flags & 0x7fffffff) * sizeof(s_havok_island_group_members), 0x12);
		}
	}
};

// the groups, each group's index list freed with the list
struct s_havok_island_split_groups : s_havok_island_group_array
{
	s_havok_island_split_groups() {}
	~s_havok_island_split_groups();
};

class c_havok_island_union_find
{
public:
	s_havok_growable_array *parents;
	s_havok_growable_array *scratch;
	long group_count;

	c_havok_island_union_find(s_havok_growable_array *parents, s_havok_growable_array *scratch);
	__declspec(noinline) ~c_havok_island_union_find();

	long join(long first, long second);
	void compress_paths();

	// starts `count` bodies each in its own group, then joins the two
	// bodies of each pair
	void havok_island_group_linked_bodies(s_havok_growable_array const *pairs, long count);
	// lists the groups
	void havok_island_export_groups(s_havok_island_split_groups *groups);

	// whether every body ended in one group
	bool single_group() const
	{
		return ((long *)parents->data)[0] == -parents->size;
	}
private:
	long root(long index);
};

#endif
