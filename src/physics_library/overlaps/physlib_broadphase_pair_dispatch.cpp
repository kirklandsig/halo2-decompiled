// @flags /O2 /GL-
// Sorts broad phase pairs so the dispatcher can skip matching additions and removals and notify
// listeners when objects start or stop overlapping. The broad phase tests their bounding boxes.
#include "physlib_broadphase_pairs.h"

// Returns true if the filter accepts the new pair. The filter takes the two collidables.
// Each endpoint follows its collidable's 0x10-byte shape header. The cast from the link
// to its collidable also preserves null.
inline bool physlib_broadphase_can_add_pair(c_physlib_broadphase_pair_filter *filter,
	s_physlib_overlap_pair const *pair)
{
	void const *first =
		static_cast<s_physlib_pair_collidable const *>((s_physlib_broadphase_pair_link const *)pair->first);
	void const *second = static_cast<s_physlib_pair_collidable const *>((s_physlib_broadphase_pair_link const *)pair->second);
	return filter->accept(first, second).value;
}

// Gives the listener that the dispatcher has for the kinds of the pair's two endpoints.
inline c_physlib_broadphase_pair_listener *physlib_broadphase_get_pair_listener(c_physlib_overlap_dispatcher *dispatcher, s_physlib_overlap_pair const *pair)
{
	return (c_physlib_broadphase_pair_listener *)((c_physlib_pair_dispatch_table *)dispatcher)->slots[
		((s_physlib_broadphase_endpoint *)pair->first)->type][((s_physlib_broadphase_endpoint *)pair->second)->type];
}

// Calls pair_added when an overlap begins and pair_removed when it ends.
// When both lists have entries, the merge needs the order from physlib_broadphase_prepare_pair_list
// to skip pairs that appear in both. Only new pairs must pass the filter.
// @retail 0x3728c0
void c_physlib_overlap_dispatcher::physlib_broadphase_dispatch_pair_changes(s_physlib_overlap_pair const *added, long added_count,
	s_physlib_overlap_pair const *removed, long removed_count, c_physlib_pair_filter_interface *pair_filter)
{
	s_physlib_overlap_pair const *added_pair = added;
	s_physlib_overlap_pair const *added_end = added + added_count;
	s_physlib_overlap_pair const *removed_pair = removed;
	s_physlib_overlap_pair const *removed_end = removed + removed_count;
	c_physlib_broadphase_pair_filter *filter = (c_physlib_broadphase_pair_filter *)pair_filter;
	s_physlib_pair_key_order less;
	while (added_pair != added_end && removed_pair != removed_end)
	{
		if (((s_physlib_broadphase_endpoint *)added_pair->first)->object_id == ((s_physlib_broadphase_endpoint *)removed_pair->first)->object_id &&
			((s_physlib_broadphase_endpoint *)removed_pair->second)->object_id == ((s_physlib_broadphase_endpoint *)added_pair->second)->object_id)
		{
			++added_pair;
			++removed_pair;
		}
		else if (less(*removed_pair, *added_pair))
		{
			physlib_broadphase_get_pair_listener(this, removed_pair)->pair_removed(removed_pair);
			++removed_pair;
		}
		else
		{
			if (physlib_broadphase_can_add_pair(filter, added_pair))
				physlib_broadphase_get_pair_listener(this, added_pair)->pair_added(added_pair);
			++added_pair;
		}
	}
	for (; added_pair < added_end; ++added_pair)
	{
		if (physlib_broadphase_can_add_pair(filter, added_pair))
			physlib_broadphase_get_pair_listener(this, added_pair)->pair_added(added_pair);
	}
	for (; removed_pair < removed_end; ++removed_pair)
		physlib_broadphase_get_pair_listener(this, removed_pair)->pair_removed(removed_pair);
}

// Sorts the pairs from first to last, both included, by the first object ID and then the second.
// @retail 0x372a80
void __cdecl physlib_broadphase_sort_pair_range(s_physlib_overlap_pair *pairs, long first, long last, s_physlib_pair_key_order less)
{
	long right = last;
	long left = first;
	// The pivot is aligned to 16 bytes, more than a pair needs, to match the original's code.
	__declspec(align(16)) s_physlib_overlap_pair pivot = pairs[(first + last) >> 1];
	do
	{
		while (less(pairs[left], pivot))
			++left;
		while (less(pivot, pairs[right]))
			--right;
		if (right < left)
			break;
		if (right != left)
		{
			s_physlib_overlap_pair swapped_pair = pairs[right];
			pairs[right] = pairs[left];
			pairs[left] = swapped_pair;
		}
		--right;
		++left;
	} while (left <= right);
	if (first < right)
		physlib_broadphase_sort_pair_range(pairs, first, right, less);
	if (left < last)
		physlib_broadphase_sort_pair_range(pairs, left, last, less);
}

// Sorts a whole list by the two object IDs.
inline void physlib_broadphase_sort_pairs(s_physlib_overlap_pair *pairs, long count, s_physlib_pair_key_order less)
{
	if (count > 1)
		physlib_broadphase_sort_pair_range(pairs, 0, count - 1, less);
}

// Puts the endpoint with the smaller object ID first in each pair, then sorts the pairs by the first ID and
// then the second.
// physlib_broadphase_dispatch_pair_changes needs this order when merging two lists.
// @retail 0x372b50
void __cdecl physlib_broadphase_prepare_pair_list(s_physlib_overlap_pair *pairs, long count)
{
	if (count)
	{
		for (long i = 0; i < count; ++i)
		{
			if (((s_physlib_broadphase_endpoint *)pairs[i].first)->object_id > ((s_physlib_broadphase_endpoint *)pairs[i].second)->object_id)
			{
				long first_endpoint = pairs[i].first;
				pairs[i].first = pairs[i].second;
				pairs[i].second = first_endpoint;
			}
		}
		physlib_broadphase_sort_pairs(pairs, count, s_physlib_pair_key_order());
	}
}
