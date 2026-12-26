/* A visibility query keeps separate lists of clusters, lights, objects and geometry instances. */

#ifndef VISIBLE_ITEM_LIST_H
#define VISIBLE_ITEM_LIST_H

#include "base_definitions.h"

/* The arrays share an index for each item. The query clears count before filling the list. */
class c_entry_list
{
public:
	c_entry_list(long maximum_count);

	~c_entry_list()
	{
		delete[] entry_flags;
		entry_flags = NULL;
		delete[] item_indices;
		item_indices = NULL;
		delete[] unused_values;
		unused_values = NULL;
		delete[] cluster_mask_indices;
		cluster_mask_indices = NULL;
	}

	void swap(short index0, short index1);

	/* Leaves the last slot free. Returns false if there is no room before it. */
	bool add(long item_index, short flags, long unused_value, short cluster_mask_index);

	/* Returns the first matching list position or NONE. */
	short find(long item_index);

	long maximum_count;
	union
	{
		short count;
		word unsigned_count;
	};
	short *entry_flags;  /* k_visible_item_*_flag */
	long *item_indices;
	long *unused_values;  /* callers pass zero */
	short *cluster_mask_indices;  /* index in the query's entries array, or NONE */
};

#endif
