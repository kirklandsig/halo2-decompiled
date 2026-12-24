// @flags /O2 /Gr
/* Frees a record pool. The function is not in record_pool.cpp because it is compiled with other settings, to
   match the original's code. */

#include "base_definitions.h"
#include "data_array.h"
#include <string.h>

// Clears the header of a pool and gives its memory back to the allocator it came from.
// @retail 0x16b5d0
void data_dispose(s_record_pool *data)
{
	c_data_allocator *allocator = data->allocator;

	memset(data, 0, sizeof(s_record_pool));
	if (allocator)
	{
		allocator->deallocate(data);
	}
}
