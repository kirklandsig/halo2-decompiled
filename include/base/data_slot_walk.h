/* Walking occupied slots in a record pool. The searches differ in when they read the upper bound. */

#ifndef DATA_SLOT_WALK_H
#define DATA_SLOT_WALK_H

#include "data_array.h"
#include "record_pool_slot.h"

/* Sets the starting pool and slot and returns true if index is nonnegative and below high_water_index.
   The slot may be free. Sets the pool and slot even on failure. Leaves datum_index alone. */
static inline bool data_iterator_start_at(s_record_pool_iterator *iterator, s_record_pool *data, long index)
{
	iterator->data = data;
	iterator->index = index;
	return iterator->index >= 0 && iterator->index < iterator->data->high_water_index;
}

/* Returns the first occupied slot at or after index, or NONE. Reads the upper bound again on each step. */
static inline long slot_walk_find_used(s_record_pool *data, long index)
{
	s_record_pool_iterator slot;

	if (data_iterator_start_at(&slot, data, index))
	{
		do
		{
			if (slot.data->bitmap[slot.index >> k_record_pool_word_shift] &
				(1 << (slot.index & k_record_pool_bit_mask)))
				return slot.index;
			slot.index++;
		}
		while (slot.index < slot.data->high_water_index);
	}
	return NONE;
}

/* Returns the next occupied record or null at the end. This and data_iterator_next_inlined use
   separate searches to match the original's code. */
static inline byte *slot_walk_advance(s_record_pool_iterator *iterator)
{
	s_record_pool *data = iterator->data;
	long index = slot_walk_find_used(data, iterator->index + 1);
	byte *result;

	if (index != NONE)
	{
		result = data->data + data->size * index;
		iterator->index = index;
		// The salt distinguishes successive records in this slot.
		iterator->datum_index = (((s_record_pool_slot *)result)->salt << k_record_pool_salt_shift) | index;
	}
	else
	{
		iterator->index = data->maximum_count;
		iterator->datum_index = NONE;
		result = 0;
	}
	return result;
}

/* Returns the first occupied slot at or after index, or NONE for a negative start or no match.
   Contrails and decals read the bitmap pointer and upper bound once per search.
   This search is separate from slot_walk_find_used to match the original's code.
   slot_walk_find_used reads the limit again in the loop. */
PRIVATE __forceinline long record_pool_find_used_index(s_record_pool *pool, long index)
{
	if (index >= 0)
	{
		long count = pool->high_water_index;
		if (index < count)
		{
			dword const *bits = pool->bitmap;
			do
			{
				if (bits[index >> k_record_pool_word_shift] & (1 << (index & k_record_pool_bit_mask)))
					return index;
				++index;
			}
			while (index < count);
		}
	}
	return NONE;
}

#endif
