/* The lists of items that the visibility query finds */

#ifndef VISIBLE_ITEM_LIST_H
#define VISIBLE_ITEM_LIST_H

#include "base_definitions.h"

/* A list of found items with their flags (k_visible_item_*_flag) and the index of the mask of the clusters they lie
   in, or NONE. Nothing uses the values in unused_values, which are 0. One place always stays free. The functions
   of the list are in frustum_projection.cpp. */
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
	bool add(long item_index, short flags, long unused_value, short cluster_mask_index);
	short find(long item_index);

	long maximum_count;
	union { short count; word unsigned_count; };
	short *entry_flags;
	long *item_indices;
	long *unused_values;
	short *cluster_mask_indices;
};

#endif
