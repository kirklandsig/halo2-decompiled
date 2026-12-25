// @flags /O2 /Gr
/* The renderer uses masked lists to visit visible clusters for decals and visible lights
   for lens flares. */

#include "base_definitions.h"

#define k_masked_list_all_mask 0xffff

typedef void (__stdcall *masked_list_proc)(long value, short mask);

struct s_masked_list
{
	byte unknown00[4];
	word count;
	byte unknown06[2];
	word *masks;
	long *values;
};

// An entry qualifies if it shares any bit with the requested mask. A mask of 0xffff includes
// even entries with no bits set. The callback receives the low 16 bits of the requested mask.
// @retail 0x163cd0
void masked_list_iterate(s_masked_list const *list, long mask, masked_list_proc proc)
{
	long i;

	for (i = 0; i < list->count; i++)
	{
		if (((short)mask & list->masks[i]) || (mask & k_masked_list_all_mask) == k_masked_list_all_mask)
		{
			proc(list->values[i], mask);
		}
	}
}
