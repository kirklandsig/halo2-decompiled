// @flags /O2 /GL-
// Sorts broad phase pairs so the dispatcher can skip matching additions and removals and notify
// listeners when objects start or stop overlapping. The broad phase tests their bounding boxes.
#include "havok_broadphase_pairs.h"

// Returns true if the filter accepts the new pair. The filter takes the two collidables.
// Each endpoint follows its collidable's 0x10-byte shape header. The cast from the link
// to its collidable also preserves null.
inline bool havok_broadphase_can_add_pair(c_havok_broadphase_pair_filter *filter, s_havok_overlap_pair const *pair)
{
	void const *first = static_cast<s_havok_pair_collidable const *>((s_havok_broadphase_pair_link const *)pair->first);
	void const *second = static_cast<s_havok_pair_collidable const *>((s_havok_broadphase_pair_link const *)pair->second);
	return filter->accept(first, second).value;
}

// Gives the listener that the dispatcher has for the kinds of the pair's two endpoints.
inline c_havok_broadphase_pair_listener *havok_broadphase_get_pair_listener(c_havok_overlap_dispatcher *dispatcher, s_havok_overlap_pair const *pair)
{
	return (c_havok_broadphase_pair_listener *)((c_havok_pair_dispatch_table *)dispatcher)->slots[
		((s_havok_broadphase_endpoint *)pair->first)->type][((s_havok_broadphase_endpoint *)pair->second)->type];
}

// Calls pair_added when an overlap begins and pair_removed when it ends.
// When both lists have entries, the merge needs the order from havok_broadphase_prepare_pair_list
// to skip pairs that appear in both. Only new pairs must pass the filter.
// @retail 0x3728c0
void c_havok_overlap_dispatcher::havok_broadphase_dispatch_pair_changes(s_havok_overlap_pair const *added, long added_count,
	s_havok_overlap_pair const *removed, long removed_count, c_havok_pair_filter_interface *pair_filter)
{
	s_havok_overlap_pair const *added_pair = added;
	s_havok_overlap_pair const *added_end = added + added_count;
	s_havok_overlap_pair const *removed_pair = removed;
	s_havok_overlap_pair const *removed_end = removed + removed_count;
	c_havok_broadphase_pair_filter *filter = (c_havok_broadphase_pair_filter *)pair_filter;
	s_havok_pair_key_order less;
	while (added_pair != added_end && removed_pair != removed_end)
	{
		if (((s_havok_broadphase_endpoint *)added_pair->first)->object_id == ((s_havok_broadphase_endpoint *)removed_pair->first)->object_id &&
			((s_havok_broadphase_endpoint *)removed_pair->second)->object_id == ((s_havok_broadphase_endpoint *)added_pair->second)->object_id)
		{
			++added_pair;
			++removed_pair;
		}
		else if (less(*removed_pair, *added_pair))
		{
			havok_broadphase_get_pair_listener(this, removed_pair)->pair_removed(removed_pair);
			++removed_pair;
		}
		else
		{
			if (havok_broadphase_can_add_pair(filter, added_pair))
				havok_broadphase_get_pair_listener(this, added_pair)->pair_added(added_pair);
			++added_pair;
		}
	}
	for (; added_pair < added_end; ++added_pair)
	{
		if (havok_broadphase_can_add_pair(filter, added_pair))
			havok_broadphase_get_pair_listener(this, added_pair)->pair_added(added_pair);
	}
	for (; removed_pair < removed_end; ++removed_pair)
		havok_broadphase_get_pair_listener(this, removed_pair)->pair_removed(removed_pair);
}

// Sorts the pairs from first to last, both included, by the first object ID and then the second.
// @retail 0x372a80
void __cdecl havok_broadphase_sort_pair_range(s_havok_overlap_pair *pairs, long first, long last, s_havok_pair_key_order less)
{
	long right = last;
	long left = first;
	// The pivot is aligned to 16 bytes, more than a pair needs, to match the original's code.
	__declspec(align(16)) s_havok_overlap_pair pivot = pairs[(first + last) >> 1];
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
			s_havok_overlap_pair swapped_pair = pairs[right];
			pairs[right] = pairs[left];
			pairs[left] = swapped_pair;
		}
		--right;
		++left;
	} while (left <= right);
	if (first < right)
		havok_broadphase_sort_pair_range(pairs, first, right, less);
	if (left < last)
		havok_broadphase_sort_pair_range(pairs, left, last, less);
}

// Sorts a whole list by the two object IDs.
inline void havok_broadphase_sort_pairs(s_havok_overlap_pair *pairs, long count, s_havok_pair_key_order less)
{
	if (count > 1)
		havok_broadphase_sort_pair_range(pairs, 0, count - 1, less);
}

// Puts the endpoint with the smaller object ID first in each pair, then sorts the pairs by the first ID and
// then the second.
// havok_broadphase_dispatch_pair_changes needs this order when merging two lists.
// @retail 0x372b50
void __cdecl havok_broadphase_prepare_pair_list(s_havok_overlap_pair *pairs, long count)
{
	if (count)
	{
		for (long i = 0; i < count; ++i)
		{
			if (((s_havok_broadphase_endpoint *)pairs[i].first)->object_id > ((s_havok_broadphase_endpoint *)pairs[i].second)->object_id)
			{
				long first_endpoint = pairs[i].first;
				pairs[i].first = pairs[i].second;
				pairs[i].second = first_endpoint;
			}
		}
		havok_broadphase_sort_pairs(pairs, count, s_havok_pair_key_order());
	}
}
