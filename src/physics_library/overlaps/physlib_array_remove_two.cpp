// @flags /O2 /GL-
// Taking the two endpoints of a box out of a sorted axis of the three-axis sweep (physlib_axis_sweep.h).
// The sweep belongs to the third-party physics library.

#include "physlib_axis_sweep.h"

// Removes the entries at two indices and keeps the order of the rest. `first` must be the lower index.
// @retail 0x2dffa0
void c_physlib_endpoint_array_view::remove_two(int first, int second)
{
	// Endpoints between the two gaps move down one slot. Those beyond both gaps move down two.
	long *cursor = data + first;
	long *end = data + second - 1;
	for (; cursor < end; cursor++)
	{
		cursor[0] = cursor[1];
	}
	end = data + size - 2;
	size -= 2;
	for (; cursor < end; cursor++)
	{
		cursor[0] = cursor[2];
	}
}
