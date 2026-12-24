/* The step of a walk over the records in use of a record pool, written so that the search reads the pool's
   high water index again for every record. It does the same as data_iterator_next_inlined of data_array.h;
   there are two to match the original's code. */

#ifndef DATA_SLOT_WALK_H
#define DATA_SLOT_WALK_H

#include "data_array.h"

/* Checks only that the index is nonnegative and below high_water_index. The slot may be free. */
static inline bool data_iterator_start_at(s_record_pool_iterator *iterator, s_record_pool *data, long index)
{
	iterator->data = data;
	iterator->index = index;
	return iterator->index >= 0 && iterator->index < iterator->data->high_water_index;
}

/* the first index in use at or after the given one, or NONE */
static inline long slot_walk_find_used(s_record_pool *data, long index)
{
	s_record_pool_iterator slot;

	if (data_iterator_start_at(&slot, data, index))
	{
		do
		{
			if (slot.data->bitmap[slot.index >> 5] & (1 << (slot.index & 0x1f)))
				return slot.index;
			slot.index++;
		}
		while (slot.index < slot.data->high_water_index);
	}
	return NONE;
}

/* moves an iterator to the next record in use and returns it, or null after the last one */
static inline byte *slot_walk_advance(s_record_pool_iterator *iterator)
{
	s_record_pool *data = iterator->data;
	long index = slot_walk_find_used(data, iterator->index + 1);
	byte *result;

	if (index != NONE)
	{
		result = data->data + data->size * index;
		iterator->index = index;
		iterator->datum_index = (*(short *)result << 16) | index;
	}
	else
	{
		iterator->index = data->maximum_count;
		iterator->datum_index = NONE;
		result = 0;
	}
	return result;
}

#endif
