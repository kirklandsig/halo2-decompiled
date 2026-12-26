// @flags /O2 /GL-
// The sweep inserts a box on one axis and returns the slots of both endpoints.

#include "havok_growable_array.h"

struct s_havok_sweep_endpoint
{
	unsigned short value;
	unsigned short id;
};

struct s_havok_sweep_axis
{
	HAVOK_GROWABLE_ARRAY_MEMBERS(s_havok_sweep_endpoint)

	void havok_sweep_axis_insert_interval(long unused, long id, unsigned short low, unsigned short high,
		unsigned short *first_slot, unsigned short *second_slot);
};

// A low sentinel stops both backward searches. For equal values, the new upper endpoint
// goes before existing entries and the new lower endpoint goes after them.
// @retail 0x2e0f80
void s_havok_sweep_axis::havok_sweep_axis_insert_interval(long unused, long id, unsigned short low, unsigned short high,
	unsigned short *first_slot, unsigned short *second_slot)
{
	long count = size + 2;
	ensure_capacity(count);
	// Start at the old upper sentinel. Entries above both new ends move two slots, those between them one.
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
