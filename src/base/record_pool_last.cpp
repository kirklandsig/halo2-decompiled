// @flags /O2 /arch:SSE /Gr
/* Finds the last record in use in a pool, for a list that wraps from its first item to its last.
   The search walks forward through all the records in use. */

#include "data_array.h"
#include "record_pool_slot.h"
#include "record_pool_last.h"

// Returns the datum index of the next record in use, or NONE after the last one. Given NONE, it returns the
// first. This copy of record_pool_next_used (record_pool.cpp) also inlines the bitmap search.
static inline long data_next_index_inlined(s_record_pool *pool, long datum_index)
{
	long start;
	long index;
	long result;

	if (datum_index == NONE)
	{
		start = 0;
	}
	else
	{
		start = (datum_index & k_record_pool_index_mask) + 1;
	}

	index = data_next_absolute_index_inlined(pool, start);
	result = NONE;
	if (index != NONE)
	{
		result = (RECORD_POOL_SLOT_AT(pool, index)->salt << k_record_pool_salt_shift) | index;
	}

	return result;
}

// Returns the datum index of the last record in use in a pool, or NONE if it is empty.
// @retail 0x16bc40
long data_last_index(s_record_pool *pool)
{
	long datum_index = NONE;
	long result;

	for (;;)
	{
		long next_index;

		result = datum_index;
		next_index = data_next_index_inlined(pool, datum_index);
		if (next_index == NONE)
		{
			break;
		}
		datum_index = next_index;
	}

	return result;
}
