// @flags /O2 /Ob1 /GL-
// An island can split when its bodies lose contact. physlib_island_group_linked_bodies
// joins the groups of each linked pair in a union-find table. Each body points to its
// parent, except the root, which holds the negative group size.
// physlib_island_export_groups lists the body indices for each resulting island.
#include "physlib_island_groups.h"
#include "physlib_overlap_pair.h"

#define k_physlib_group_indices_memory_tag 1

inline void physlib_island_indices_reserve(s_physlib_growable_array *array, long count)
{
	long capacity = array->capacity_and_flags & k_physlib_array_capacity_mask;
	if (capacity < count)
	{
		capacity *= 2;
		if (count >= capacity)
		{
			capacity = count;
		}
		physlib_array_set_capacity(array, capacity, sizeof(long));
	}
}

inline void physlib_island_indices_resize(s_physlib_growable_array *array, long count)
{
	long capacity = array->capacity_and_flags & k_physlib_array_capacity_mask;
	if (capacity < count)
	{
		capacity *= 2;
		physlib_array_set_capacity(array, count >= capacity ? count : capacity, sizeof(long));
	}
	array->size = count;
}

inline s_physlib_island_group_members &physlib_island_append_group(s_physlib_island_split_groups *groups)
{
	long count = groups->size + 1;
	long capacity = groups->capacity_and_flags & k_physlib_array_capacity_mask;
	if (capacity < count)
	{
		capacity *= 2;
		physlib_array_set_capacity(groups, count >= capacity ? count : capacity,
			sizeof(s_physlib_island_group_members));
	}
	groups->size = count;
	return groups->data[count - 1];
}

// Save the caller's parent and scratch arrays for grouping bodies.
// The constructor leaves group_count unset.
// @retail 0x3720a0
c_physlib_island_union_find::c_physlib_island_union_find(s_physlib_growable_array *parents_,
	s_physlib_growable_array *scratch_)
	: parents(parents_), scratch(scratch_)
{
}

c_physlib_island_union_find::~c_physlib_island_union_find()
{
}

// Return the root index of the group containing body top.
// The first walk finds the root. The second points every node on the path directly at it.
// Both work arrays store longs behind the generic array header.
__forceinline long c_physlib_island_union_find::root(long top)
{
	long node = top;
	while (((long *)parents->data)[top] >= 0)
		top = ((long *)parents->data)[top];
	while (((long *)parents->data)[node] >= 0)
	{
		long next = ((long *)parents->data)[node];
		((long *)parents->data)[node] = top;
		node = next;
	}
	return node;
}

// Joins the two bodies' groups and returns the common root index.
// The lower root index wins so that export visits the root before any other member of its group.
// @retail 0x3720c0
long c_physlib_island_union_find::join(long first, long second)
{
	long left = root(first);
	long right = root(second);
	if (left != right)
	{
		// Each root stores the negative of its group size.
		long left_entry = ((long *)parents->data)[left];
		long right_entry = ((long *)parents->data)[right];
		if (left < right)
		{
			((long *)parents->data)[left] += right_entry;
			((long *)parents->data)[right] = left;
		}
		else
		{
			((long *)parents->data)[right] += left_entry;
			((long *)parents->data)[left] = right;
		}
	}
	return left < right ? left : right;
}

inline long *physlib_island_indices_begin(s_physlib_growable_array const &array)
{
	return (long *)array.data;
}

inline long *physlib_island_indices_end(s_physlib_growable_array const &array)
{
	return (long *)array.data + array.size;
}

// Point each nonroot body in parents directly at its final root.
// Update the root index for each pair in scratch. Roots keep their negative sizes.
// @retail 0x372180
void c_physlib_island_union_find::compress_paths()
{
	long *current = physlib_island_indices_begin(*parents);
	long *end = physlib_island_indices_end(*parents);
	for (; current != end; ++current)
	{
		if (*current >= 0)
			while (((long *)parents->data)[*current] >= 0)
				*current = ((long *)parents->data)[*current];
	}
	current = physlib_island_indices_begin(*scratch);
	end = physlib_island_indices_end(*scratch);
	for (; current != end; ++current)
		while (((long *)parents->data)[*current] >= 0)
			*current = ((long *)parents->data)[*current];
}

// Group bodies connected by the supplied pairs, including bodies linked through other bodies.
// Each body starts in a separate group. The scratch array records a root for each pair.
// @retail 0x372200
void c_physlib_island_union_find::physlib_island_group_linked_bodies(s_physlib_growable_array const *pairs,
	long body_count)
{
	physlib_island_indices_resize(parents, body_count);
	for (long i = 0; i < body_count; ++i)
		((long *)parents->data)[i] = -1;
	scratch->size = 0;
	physlib_island_indices_reserve(scratch, pairs->size);
	physlib_island_indices_resize(scratch, pairs->size);
	for (long i = 0; i < pairs->size; ++i)
	{
		// The splitter uses its stack pair array for body indices in place of endpoint addresses.
		s_physlib_overlap_pair const *pair = (s_physlib_overlap_pair const *)pairs->data + i;
		long second = pair->second;
		long *pair_root = (long *)scratch->data + i;
		long first = pair->first;
		if (first < second)
			*pair_root = join(first, second);
		else
			*pair_root = join(second, first);
	}
	compress_paths();
	// The splitter gets the number of groups from the exported array's size.
	group_count = 0;
}

// Append one list of body indices per connected group, in order of root index.
// As export visits the bodies in order, it replaces each root's size with its output group index.
// It clears both work arrays but keeps their storage.
// @retail 0x372390
void c_physlib_island_union_find::physlib_island_export_groups(s_physlib_island_split_groups *groups)
{
	for (long i = 0; i < parents->size; ++i)
	{
		if (((long *)parents->data)[i] < 0)
		{
			s_physlib_island_group_members &group = physlib_island_append_group(groups);
			long count = -((long *)parents->data)[i];
			group.data = (long *)g_physlib_block_allocator->allocate(count * sizeof(long), k_physlib_group_indices_memory_tag);
			group.size = -((long *)parents->data)[i];
			group.data[0] = i;
			group.written = 1;
			((long *)parents->data)[i] = groups->size - 1;
		}
		else
		{
			long root = ((long *)parents->data)[i];
			long group_index = ((long *)parents->data)[root];
			s_physlib_island_group_members &group = groups->data[group_index];
			group.data[group.written] = i;
			++group.written;
		}
	}
	physlib_island_indices_resize(parents, 0);
	physlib_island_indices_resize(scratch, 0);
}
