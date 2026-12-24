// @flags /O2 /GL-
#include "havok_broadphase_pairs.h"

inline bool havok_broadphase_can_add_pair(c_havok_broadphase_pair_filter *filter, s_havok_stack_pair_entry const *pair)
{
	void const *first = pair->first ? (char const *)pair->first - 0x10 : 0;
	void const *second = pair->second ? (char const *)pair->second - 0x10 : 0;
	return filter->accept(first, second).value;
}
inline c_havok_broadphase_pair_listener *havok_broadphase_get_pair_listener(c_havok_overlap_dispatcher *dispatcher, s_havok_stack_pair_entry const *pair)
{
	return (c_havok_broadphase_pair_listener *)((c_havok_pair_dispatch_table *)dispatcher)->slots[
		((s_havok_broadphase_endpoint *)pair->first)->kind][((s_havok_broadphase_endpoint *)pair->second)->kind];
}

// Equal keys cancel before either callback. Removal needs no admission test.
// @retail 0x3728c0
void c_havok_overlap_dispatcher::havok_broadphase_dispatch_pair_changes(s_havok_stack_pair_entry const *added, long added_count,
	s_havok_stack_pair_entry const *removed, long removed_count, c_havok_pair_filter_interface *listener)
{
	s_havok_stack_pair_entry const *added_pair = added;
	s_havok_stack_pair_entry const *added_end = added + added_count;
	s_havok_stack_pair_entry const *removed_pair = removed;
	s_havok_stack_pair_entry const *removed_end = removed + removed_count;
	c_havok_broadphase_pair_filter *filter = (c_havok_broadphase_pair_filter *)listener;
	s_havok_pair_key_order less;
	while (added_pair != added_end && removed_pair != removed_end)
	{
		if (((s_havok_broadphase_endpoint *)added_pair->first)->key == ((s_havok_broadphase_endpoint *)removed_pair->first)->key &&
			((s_havok_broadphase_endpoint *)removed_pair->second)->key == ((s_havok_broadphase_endpoint *)added_pair->second)->key)
		{
			++added_pair;
			++removed_pair;
		}
		else if (less(*removed_pair, *added_pair))
		{
			havok_broadphase_get_pair_listener(this, removed_pair)->slot_2(removed_pair);
			++removed_pair;
		}
		else
		{
			if (havok_broadphase_can_add_pair(filter, added_pair))
				havok_broadphase_get_pair_listener(this, added_pair)->slot_1(added_pair);
			++added_pair;
		}
	}
	for (; added_pair < added_end; ++added_pair)
	{
		if (havok_broadphase_can_add_pair(filter, added_pair))
			havok_broadphase_get_pair_listener(this, added_pair)->slot_1(added_pair);
	}
	for (; removed_pair < removed_end; ++removed_pair)
		havok_broadphase_get_pair_listener(this, removed_pair)->slot_2(removed_pair);
}

// Sorts an inclusive range of overlap pairs by the first key and then the second.
// @retail 0x372a80
void __cdecl havok_broadphase_sort_pair_range(s_havok_stack_pair_entry *pairs, long first, long last, s_havok_pair_key_order less)
{
	long right = last;
	long left = first;
	// The retail pivot slot is 16-byte aligned although a pair occupies eight bytes.
	__declspec(align(16)) s_havok_stack_pair_entry pivot = pairs[(first + last) >> 1];
	do
	{
		while (less(pairs[left], pivot)) ++left;
		while (less(pivot, pairs[right])) --right;
		if (right < left) break;
		if (right != left)
		{
			s_havok_stack_pair_entry temporary = pairs[right];
			pairs[right] = pairs[left];
			pairs[left] = temporary;
		}
		--right;
		++left;
	} while (left <= right);
	if (first < right)
		havok_broadphase_sort_pair_range(pairs, first, right, less);
	if (left < last)
		havok_broadphase_sort_pair_range(pairs, left, last, less);
}

inline void havok_broadphase_sort_pairs(s_havok_stack_pair_entry *pairs, long count, s_havok_pair_key_order less)
{
	if (count > 1)
		havok_broadphase_sort_pair_range(pairs, 0, count - 1, less);
}

// Puts the smaller key first in each pair and sorts the pairs by both keys for dispatch.
// @retail 0x372b50
void __cdecl havok_broadphase_prepare_pair_list(s_havok_stack_pair_entry *pairs, long count)
{
	if (count)
	{
		for (long i = 0; i < count; ++i)
		{
			if (((s_havok_broadphase_endpoint *)pairs[i].first)->key > ((s_havok_broadphase_endpoint *)pairs[i].second)->key)
			{
				long temporary = pairs[i].first;
				pairs[i].first = pairs[i].second;
				pairs[i].second = temporary;
			}
		}
		havok_broadphase_sort_pairs(pairs, count, s_havok_pair_key_order());
	}
}
