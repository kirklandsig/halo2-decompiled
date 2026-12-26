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
// The PC build supplies this empty slot because the physics world calls volumes through a common table.
void callback_empty();

void c_havok_observed_query_volume::empty_overlap_callback()
{
	callback_empty();
}
#endif

// This is another view of the same volume, with the same destruction listeners. Its overlap listeners are pointers
// where c_havok_observed_query_volume has words, so it has a destructor of its own with the same loop.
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
