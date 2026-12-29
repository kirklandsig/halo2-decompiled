// @flags /O2 /Gr
/* Walks a masked list and calls a function for each item whose flags share a bit with a mask.
   A masked list is a c_visible_item_list, the visible items of one kind with 16 flag bits for each.
   The renderer uses masked lists to visit visible clusters, the regions of the level, for decals
   and visible lights for lens flares. Both callers set all 16 bits and so visit every item. */

#include "visible_item_list.h"

#define k_masked_list_all_mask 0xffff

typedef void (__stdcall *masked_list_proc)(long item_index, short requested_flags);

// The visibility query exposes its cluster and light lists under this name.
struct s_masked_list;

// Calls visit for each matching item, passing its index and the low 16 bits of the requested mask.
// An entry matches if it shares any bit with the mask. Setting all 16 low bits includes even
// entries with no bits set.
// @retail 0x163cd0
void masked_list_iterate(s_masked_list const *list, long mask, masked_list_proc visit)
{
	long i;

	for (i = 0; i < ((c_visible_item_list const *)list)->unsigned_count; i++)
	{
		if (((short)mask & (word)((c_visible_item_list const *)list)->item_flags[i]) ||
			(mask & k_masked_list_all_mask) == k_masked_list_all_mask)
		{
			visit(((c_visible_item_list const *)list)->item_indices[i], mask);
		}
	}
}
