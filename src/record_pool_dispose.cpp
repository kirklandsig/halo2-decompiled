// @flags /O2 /Gr
/* Clears a record pool's header and returns the block to its allocator if it has one. */

#include "base_definitions.h"
#include "data_array.h"
#include <string.h>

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
