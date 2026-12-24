// @flags /O2 /GL-
#include "havok_volume_overlap_listeners.h"
// Adds a listener to the overlap volume, growing its listener array if full.
// @retail 0x315910
void c_havok_overlap_volume_view::havok_volume_add_overlap_listener(void *listener)
{
	s_havok_listener_array &array = overlap_listeners;
	if (array.size == (array.capacity_and_flags & 0x7fffffff))
		havok_array_double_capacity(&array, 4);
	array.data[array.size] = listener;
	array.size++;
}
