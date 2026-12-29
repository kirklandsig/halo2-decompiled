// @flags /O2 /arch:SSE /Gr
/* The lists that a visibility query fills, each with the clusters, lights, objects or pieces of geometry that
   it found. */

#include "base_definitions.h"
#include "visible_item_list.h"
#include "globals.h"
#include <stdarg.h>

// Allocates four arrays of maximum_count slots that share one index for each item. add reserves the last slot.
// The constructor leaves the count unset. The visibility query clears it before it fills the list.
// @retail 0x163c40
c_visible_item_list::c_visible_item_list(long maximum_count)
{
	item_indices = new long[maximum_count];
	item_flags = new short[maximum_count];
	this->maximum_count = maximum_count;
	unused_values = new long[maximum_count];
	cluster_mask_indices = new short[maximum_count];
}

// Appends the item and returns true if it fits.
// cluster_mask_index selects a mask in the query's cluster_masks array or is NONE.
// Each set bit normally marks a cluster in the query results that the item lies in.
// When the mask pool fills, items that need a new mask reuse mask zero.
// Returns false if only the reserved last slot remains or the list is full.
// @retail 0x163c80
bool c_visible_item_list::add(long item_index, short flags, long unused_value, short cluster_mask_index)
{
	bool result = false;

	if (unsigned_count < maximum_count - 1)
	{
		item_indices[unsigned_count] = item_index;
		item_flags[unsigned_count] = flags;
		unused_values[unsigned_count] = unused_value;
		cluster_mask_indices[unsigned_count] = cluster_mask_index;
		unsigned_count++;
		result = true;
	}
	return result;
}

// @retail 0x163d20
short c_visible_item_list::find(long item_index)
{
	for (long i = 0; i < unsigned_count; i++)
	{
		if (item_indices[i] == item_index)
			return (short)i;
	}
	return NONE;
}

// @retail 0x163d50
void c_visible_item_list::swap(short index0, short index1)
{
	long item_index = item_indices[index0];
	item_indices[index0] = item_indices[index1];
	item_indices[index1] = item_index;
	short flags = item_flags[index0];
	item_flags[index0] = item_flags[index1];
	item_flags[index1] = flags;
	long unused_value = unused_values[index0];
	unused_values[index0] = unused_values[index1];
	unused_values[index1] = unused_value;
	short cluster_mask_index = cluster_mask_indices[index0];
	cluster_mask_indices[index0] = cluster_mask_indices[index1];
	cluster_mask_indices[index1] = cluster_mask_index;
}
