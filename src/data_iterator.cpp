// @flags /O2 /Gr
/* The step of a walk over the records in use of a record pool that also keeps the address of the current
   record. */

#include "base_definitions.h"
#include "data_array.h"

/* Steps to the next record in use and returns false after the last one. Written this way to match the
   original's code, here and in the callers. */
// @retail 0x6b380
bool data_datum_iterator_next(s_data_datum_iterator *iterator)
{
	iterator->datum = data_iterator_next_calling((s_record_pool_iterator *)&iterator->data);
	return iterator->datum != 0;
}
