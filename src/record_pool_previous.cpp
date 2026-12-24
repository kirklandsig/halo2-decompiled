// @flags /O2 /Ob1 /Gr
/* Steps backwards through the records of a pool, the counterpart of record_pool_next_used in
   record_pool.cpp. */

#include "base_definitions.h"
#include "data_array.h"

// Returns the datum index of the last record in use before the given one, or the last of all for -1. Returns
// -1 if there is none; the loop then also reads the place in front of the first record, with the same result.
// @retail 0x16bcc0
long record_pool_previous_used(s_record_pool *data, long datum_index)
{
	long result = NONE;
	long index;

	if (datum_index == NONE)
	{
		index = data->high_water_index - 1;
	}
	else
	{
		index = (datum_index & 0xffff) - 1;
	}

	if (index >= 0 && index < data->high_water_index)
	{
		byte *datum = data->data + data->size * index;
		do
		{
			if (*(short *)datum)
			{
				result = (*(short *)datum << 16) | index;
				break;
			}
			datum -= data->size;
		}
		while (index-- >= 0);
	}
	return result;
}
