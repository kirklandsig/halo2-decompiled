// @flags /O2 /Ob1 /Gr
/* Steps backwards through the records of a pool, the counterpart of record_pool_next_used in
   record_pool.cpp. */

#include "data_array.h"
#include "record_pool_slot.h"
#include "record_pool_previous.h"

#define k_datum_index_mask 0xffff
#define k_datum_salt_shift 16

// Searches backwards from the preceding slot, or from the highest used slot for -1.
// Returns the datum index or -1 if none is found. If the scan passes slot zero, the loop reads
// one slot before the array with index -1, so the result is still -1.
// @retail 0x16bcc0
long record_pool_previous_used(s_record_pool *pool, long datum_index)
{
	long result = NONE;
	long index;

	if (datum_index == NONE)
	{
		index = pool->high_water_index - 1;
	}
	else
	{
		index = (datum_index & k_datum_index_mask) - 1;
	}

	if (index >= 0 && index < pool->high_water_index)
	{
		byte *datum = pool->data + pool->size * index;
		do
		{
			if (((s_record_pool_slot *)datum)->salt)
			{
				result = (((s_record_pool_slot *)datum)->salt << k_datum_salt_shift) | index;
				break;
			}
			datum -= pool->size;
		}
		while (index-- >= 0);
	}
	return result;
}
