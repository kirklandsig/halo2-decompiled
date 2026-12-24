/* Copies of data_datum_iterator_next (src/data_iterator.cpp), the step of a walk over a record pool that
   keeps the address of the current record. They are for callers in which the original's code has the step
   written out in place of a call. */

#ifndef DATA_ITERATOR_H
#define DATA_ITERATOR_H

#include "data_array.h"

/* makes the record at an index the current one */
static inline void data_datum_iterator_set_current(s_data_datum_iterator *iterator, s_record_pool *data, long index)
{
	iterator->datum = data->data + data->size * index;
	iterator->index = index;
	iterator->datum_index = (*(short *)iterator->datum << 16) | index;
}

/* steps to the next record in use, with the search for it written out too; false after the last one */
static inline bool data_datum_iterator_next_inlined(s_data_datum_iterator *iterator)
{
	s_record_pool *data = iterator->data;
	long index = data_find_index(data, iterator->index + 1);
	byte *datum;

	if (index != NONE)
	{
		datum = data->data + data->size * index;
		iterator->index = index;
		iterator->datum_index = (*(short *)datum << 16) | index;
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

/* the same step with a call for the search */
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
