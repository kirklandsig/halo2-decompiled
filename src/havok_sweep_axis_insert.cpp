// @flags /O2 /GL-
// Havok (third-party physics library): inserting an interval's two endpoints
// into a sorted list of endpoints, returning where each one went.
#include "growable_array_2d91d0.h"

struct s_havok_sweep_endpoint
{
	unsigned short value;
	unsigned short id;
};

struct s_havok_sweep_axis
{
	ELEMENTS_2D91D0_MEMBERS(s_havok_sweep_endpoint)

	void havok_sweep_axis_insert_interval(long unused, long id, unsigned short low, unsigned short high,
		unsigned short *first_slot, unsigned short *second_slot);
};

// the list starts with an endpoint lower than any other, so neither search
// runs off its start
// @retail 0x2e0f80
void s_havok_sweep_axis::havok_sweep_axis_insert_interval(long unused, long id, unsigned short low, unsigned short high,
	unsigned short *first_slot, unsigned short *second_slot)
{
	long count = size + 2;
	ensure_capacity(count);
	s_havok_sweep_endpoint *entry = &data[count - 3];
	size = count;
	while (high <= entry->value)
	{
		entry[2] = entry[0];
		entry--;
	}
	entry[2].value = high;
	entry[2].id = (unsigned short)id;
	*second_slot = (unsigned short)(entry - data + 2);
	while (low < entry->value)
	{
		entry[1] = entry[0];
		entry--;
	}
	entry[1].id = (unsigned short)id;
	entry[1].value = low;
	*first_slot = (unsigned short)(entry - data + 1);
}
