// @flags /O2 /GL-
// A query volume registers listeners for bodies entering or leaving its bounds.
// The newest listener receives each event first.
#include "physlib_volume_overlap_listeners.h"

// Appends an overlap listener without checking for duplicates.
// The listener's first virtual method handles entry and its second handles removal.
// See c_physlib_overlap_callbacks in boundary_overlap_listener.h.
// The first allocation holds one four-byte pointer. Each later allocation doubles the capacity.
// @retail 0x315910
void c_physlib_overlap_volume_view::physlib_volume_add_overlap_listener(void *listener)
{
	s_physlib_listener_array &array = overlap_listeners;
	if (array.size == (array.capacity_and_flags & k_physlib_array_capacity_mask))
		physlib_array_double_capacity(&array, (long)sizeof(void *));
	array.data[array.size] = listener;
	array.size++;
}
