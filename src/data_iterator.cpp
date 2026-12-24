// @flags /O2 /Gr
/* DATA_ITERATOR.CPP: the data iterator that remembers its current datum, used
   all over the game (lane D) */

#include "base_definitions.h"
#include "data_array.h"

/* steps to the next used datum through the pool iterator's own step, as the player
   iterators do; written this way its callers treat the call as one that may write
   memory, which retail's 0x2c9a73 shows (it reads its guard's field again) */
// @retail 0x6b380
bool data_datum_iterator_next(s_data_datum_iterator *iterator)
{
	iterator->datum = data_iterator_next_calling((s_record_pool_iterator *)&iterator->data);
	return iterator->datum != 0;
}
