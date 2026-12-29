// @flags /O2 /GL-
// A listener can stop receiving world destruction events by clearing its slot.
// The notification loop skips empty slots and closes the gaps after the callbacks finish.

#include "physlib_collision_listeners.h"

// Clears the destruction listener's slot. The callback must be registered.
// A failed lookup returns -1, so the write would clear the pointer just before the array.
// @retail 0x30c470
void c_physlib_world_destruction_listener_list::detach(void *callback)
{
	entries[find(callback)] = 0;
}
