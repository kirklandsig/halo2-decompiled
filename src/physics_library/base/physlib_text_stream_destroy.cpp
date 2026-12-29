// @flags /O2 /GL- /GX
// Destroying a text stream releases its reference to the destination stream.

#include "physlib_text_stream.h"
#include "physlib_reference.h"

// Releases the text stream's reference to its destination.
// The last release deletes the destination unless it lies in the loaded map's tag memory,
// where it keeps one reference. The test also accepts the address just past that memory.
// With no map loaded, it accepts only the tag memory base address.
// @retail 0x2d8e70
c_physlib_text_stream::~c_physlib_text_stream()
{
	c_physlib_referenced_object *object = destination;
	if (object)
	{
		object->reference_count--;
		if (object->reference_count == 0)
		{
			if (physlib_object_is_cache_resident((long)object))
			{
				object->reference_count = 1;
			}
			else
			{
				// Calling the deleting destructor directly avoids a second null check.
				((c_physlib_stream_deletion_view *)object)->destroy(k_physlib_destroy_free_storage_flag);
			}
		}
	}
}
