/* A visibility query keeps separate lists of clusters, lights, objects and geometry instances. */

#ifndef VISIBLE_ITEM_LIST_H
#define VISIBLE_ITEM_LIST_H

#include "base_definitions.h"

/* One of these lists: the things of one kind that the query found, with what it says about each. The arrays share an
   index for each item. The query clears count before filling the list. */
class c_visible_item_list
{
public:
	/* Allocates the arrays for maximum_count items and leaves count unset. */
	c_visible_item_list(long maximum_count);

	~c_visible_item_list()
	{
		delete[] item_flags;
		item_flags = NULL;
		delete[] item_indices;
		item_indices = NULL;
		delete[] unused_values;
		unused_values = NULL;
		delete[] cluster_mask_indices;
		cluster_mask_indices = NULL;
	}

	/* Exchanges two items of the list. */
	void swap(short index0, short index1);

	/* Adds an item and returns true if it fits before the reserved last slot. Otherwise returns false. */
	bool add(long item_index, short flags, long unused_value, short cluster_mask_index);

	/* Returns the first matching list position or NONE. */
	short find(long item_index);

	long maximum_count;
	union
	{
		short count;
		word unsigned_count;
	};
	short *item_flags;  /* k_visible_item_*_flag */
	long *item_indices;  /* of a cluster or an instance in the level, or of an object or a light */
	long *unused_values;  /* callers pass zero */
	short *cluster_mask_indices;  /* index in the query's cluster_masks, or NONE */
};

#endif
