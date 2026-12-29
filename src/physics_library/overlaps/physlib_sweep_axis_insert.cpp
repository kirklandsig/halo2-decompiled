// @flags /O2 /GL-
// The sweep finds overlapping bounding boxes. Each axis keeps a sorted list of box endpoints.
// A slot is an endpoint's position in that list.

#include "physlib_axis_sweep.h"

// Inserts a box's endpoints into the sorted axis and returns their slots.
// For equal values, the new upper endpoint goes before existing entries and the lower one after them.
// The low sentinel stops both searches. The caller updates the slots of displaced endpoints.
// @retail 0x2e0f80
void s_physlib_sweep_axis::physlib_sweep_axis_insert_interval(long unused, long id, unsigned short low,
	unsigned short high, unsigned short *first_slot, unsigned short *second_slot)
{
	long count = size + 2;
	ensure_capacity(count);
	// Start at the old upper sentinel. Entries above both new ends move two slots, those between them one.
	s_physlib_sweep_endpoint *entry = &data[count - 3];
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
