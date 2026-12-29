// @flags /O2 /GL-
// Contact listeners can leave the world list during a callback. The world skips cleared
// slots and compacts the list after it finishes sending the event.

#include "physlib_world_contact_events.h"

// Removes a contact listener by clearing its slot in the world's list.
// The listener must be registered. A missing listener gives index -1, so the write
// clears the slot immediately before the array.
// @retail 0x30c420
void c_physlib_world_contact_unsubscription::physlib_world_remove_contact_listener(c_physlib_world_contact_listener *listener)
{
	int index = listeners.index_of(listener);
	listeners.data[index] = 0;
}
