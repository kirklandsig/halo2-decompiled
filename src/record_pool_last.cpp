// @flags /O2 /arch:SSE /Gr

#include "base_definitions.h"
#include "data_array.h"
#include "record_pool_last.h"

// Finds the next occupied slot, starting at the first for NONE. The high half of the returned index
// comes from the record so it identifies the current occupant of the slot.
static inline long data_next_index_inlined(s_record_pool *data, long datum_index)
{
	long start;
	long index;
	long result;

	if (datum_index == NONE)
	{
		start = 0;
	}
	else
	{
		start = (datum_index & 0xffff) + 1;
	}

	index = data_next_absolute_index_inlined(data, start);
	result = NONE;
	if (index != NONE)
	{
		result = (*(short *)(data->data + data->size * index) << 16) | index;
	}

	return result;
}

// Returns the index of the last element in use of a data array, or NONE if it is empty.
// @retail 0x16bc40
long data_last_index(s_record_pool *data)
{
	long datum_index = NONE;
	long result;

	for (;;)
	{
		long next_index;

		result = datum_index;
		next_index = data_next_index_inlined(data, datum_index);
		if (next_index == NONE)
		{
			break;
		}
		datum_index = next_index;
	}

	return result;
}
