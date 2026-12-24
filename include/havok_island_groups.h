// The island splitter uses a parent table to group connected bodies. Each root stores the
// negative of its group size. The exported groups own separate lists of body indices.
#ifndef HAVOK_ISLAND_GROUPS_H
#define HAVOK_ISLAND_GROUPS_H
#include "havok_growable_array.h"

// The empty union-find destructor shares this function's code.
void callback_empty();

// During export, written counts the indices already filled out of the group's full size.
struct s_havok_island_group_members
{
	long *data;
	long size;
	long written;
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

// Destroying the group list also frees each group's body indices.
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

	void havok_island_group_linked_bodies(s_havok_growable_array const *pairs, long count);
	void havok_island_export_groups(s_havok_island_split_groups *groups);

	// Body zero is always a root because joins keep the lower index.
	bool single_group() const
	{
		return ((long *)parents->data)[0] == -parents->size;
	}
private:
	long root(long index);
};

#endif
