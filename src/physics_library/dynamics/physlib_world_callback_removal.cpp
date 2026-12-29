// @flags /O2 /GL-
// The physics world keeps a list of callbacks for islands that wake up or go to sleep.
// Clearing a slot lets a callback leave the list while the world is notifying listeners.

#include "physlib_collision_listeners.h"

// Removes an island listener by clearing its slot in the world's list.
// The listener must be registered. A failed search returns -1, so the write would clear the pointer
// immediately before the array.
// @retail 0x30c3e0
void c_physlib_world_island_listener_list::remove(void *callback)
{
	entries[find(callback)] = 0;
}
