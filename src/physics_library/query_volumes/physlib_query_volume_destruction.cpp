// @flags /O2 /GL- /GX
// The destructors of the query volumes. A query volume is a box or a shape placed in the physics world
// that keeps a list of the bodies overlapping it. When it goes away, it notifies its destruction listeners
// from the last array entry to the first, skipping empty entries. Then the base class releases the shape.

#include "observed_query_volume.h"
#include "placed_query_shape.h"
#include "physlib_class_descriptors.h"

// @retail 0x315950
c_physlib_observed_query_volume::~c_physlib_observed_query_volume()
{
	int const size = destruction_listeners.size;
	for (int i = size - 1; i >= 0; i--)
	{
		c_physlib_volume_destruction_listener *listener = destruction_listeners.data[i];
		if (listener)
		{
			listener->object_destroyed(this);
		}
	}
}

void *c_physlib_observed_query_volume::get_type_descriptor()
{
	return physlib_query_volume_get_class();
}

// Notifies destruction listeners from last to first and skips empty entries.
// This view of the same volume stores overlap listeners as pointers where c_physlib_observed_query_volume
// stores words. It therefore has its own destructor with the same loop over destruction listeners.
// After the callbacks, the two listener arrays free any storage they own.
c_physlib_overlap_volume::~c_physlib_overlap_volume()
{
	int const count = destruction_listeners.size;
	for (int i = count - 1; i >= 0; --i)
	{
		c_physlib_volume_destruction_listener *listener = destruction_listeners.data[i];
		if (listener)
			listener->object_destroyed(this);
	}
}

c_physlib_placed_query_volume::~c_physlib_placed_query_volume()
{
}
