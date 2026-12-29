/* Copies of data_datum_iterator_next (src/base/data_iterator.cpp), the step of a walk over a record pool that
   keeps the address of the current record. They are for callers in which the original's code has the step
   written out in place of a call. */

#ifndef DATA_ITERATOR_H
#define DATA_ITERATOR_H

#include "data_array.h"

/* Records the address and both indices for a slot the caller knows is occupied. */
static inline void data_datum_iterator_set_current(s_data_datum_iterator *iterator, s_record_pool *data, long index)
{
	iterator->datum = data->data + data->size * index;
	iterator->index = index;
	iterator->datum_index = (((s_record_pool_slot *)iterator->datum)->salt << k_record_pool_salt_shift) | index;
}

/* Advances to the next occupied record and returns true if it finds one. Searches the bitmap inline.
   Both steps return false at the end, set index to maximum_count, set datum_index to NONE
   and clear the record pointer. */
static inline bool data_datum_iterator_next_inlined(s_data_datum_iterator *iterator)
{
	s_record_pool *data = iterator->data;
	long index = data_find_index(data, iterator->index + 1);
	byte *datum;

	if (index != NONE)
	{
		datum = data->data + data->size * index;
		iterator->index = index;
		iterator->datum_index = (((s_record_pool_slot *)datum)->salt << k_record_pool_salt_shift) | index;
	}
	else
	{
		iterator->index = data->maximum_count;
		iterator->datum_index = NONE;
		datum = 0;
	}
	iterator->datum = datum;
	return datum != 0;
}

/* Advances to the next occupied record and returns true if it finds one.
   Calls record_pool_get_next_used_index to search the bitmap. */
static inline bool data_datum_iterator_next_called(s_data_datum_iterator *iterator)
{
	s_record_pool *data = iterator->data;
	long index = record_pool_get_next_used_index(data, iterator->index + 1);

	if (index != NONE)
	{
		data_datum_iterator_set_current(iterator, data, index);
	}
	else
	{
		iterator->index = data->maximum_count;
		iterator->datum_index = NONE;
		iterator->datum = 0;
	}
	return iterator->datum != 0;
}

#endif
