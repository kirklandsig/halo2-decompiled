// @flags /O2 /Gr
// An iterator over the records in use in a record pool. It keeps both the index and the address of the current record.

#include "data_array.h"

/* Steps to the next record in use and returns false after the last one. The fields from data onward
   form an s_record_pool_iterator. Written this way to match the original's code, here and in the callers. */
// @retail 0x6b380
bool data_datum_iterator_next(s_data_datum_iterator *iterator)
{
	iterator->datum = data_iterator_next_calling((s_record_pool_iterator *)&iterator->data);
	return iterator->datum != 0;
}
