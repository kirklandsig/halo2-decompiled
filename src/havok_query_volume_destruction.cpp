// @flags /O2 /GL- /GX
// Query volumes notify destruction listeners from the last array entry to the first,
// skipping empty entries before the base class releases the shape.

#include "observed_query_volume.h"
#include "placed_query_shape.h"
#include "havok_class_descriptors.h"

// @retail 0x315950
c_havok_observed_query_volume::~c_havok_observed_query_volume()
{
	int const size = destruction_listeners.size;
	for (int i = size - 1; i >= 0; i--)
	{
		c_havok_volume_destruction_listener *listener = destruction_listeners.data[i];
		if (listener)
		{
			listener->object_destroyed(this);
		}
	}
}

void *c_havok_observed_query_volume::get_type_descriptor()
{
	return havok_query_volume_get_class();
}

#if GAME_BUILD
// Does nothing. The PC build needs this slot because the physics world calls volumes through a common table.
void callback_empty();

void c_havok_observed_query_volume::empty_overlap_callback()
{
	callback_empty();
}
#endif

// Notifies destruction listeners from last to first and skips empty entries.
// This view of the same volume stores overlap listeners as pointers where c_havok_observed_query_volume
// stores words. It therefore has its own destructor with the same loop over destruction listeners.
// After the callbacks, the two listener arrays free any storage they own.
c_havok_overlap_volume::~c_havok_overlap_volume()
{
	int const count = destruction_listeners.size;
	for (int i = count - 1; i >= 0; --i)
	{
		c_havok_volume_destruction_listener *listener = destruction_listeners.data[i];
		if (listener)
			listener->object_destroyed(this);
	}
}

c_havok_placed_query_shape::~c_havok_placed_query_shape()
{
}
