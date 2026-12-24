// @flags /O2 /Gr
/* RECORD_POOL_DISPOSE.CPP: data_dispose, apart from the rest of the data array code
   (record_pool.cpp is built /Ob1) because retail inlines it into its
   callers, and LTCG does not inline a function out of an /Ob1 file */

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
