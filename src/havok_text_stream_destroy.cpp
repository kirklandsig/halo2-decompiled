// @flags /O2 /GL- /GX
// Destroying a text stream releases its reference to the destination stream.

#include "havok_text_stream.h"
#include "havok_reference.h"

// Releases the text stream's reference to its destination.
// The last release deletes the destination. A destination stored in the loaded map's tag data is not
// deleted and keeps one reference even after the last writer releases it.
// @retail 0x2d8e70
c_havok_text_stream::~c_havok_text_stream()
{
	c_havok_referenced_object *object = destination;
	if (object)
	{
		object->reference_count--;
		if (object->reference_count == 0)
		{
			if (havok_object_is_cache_resident((long)object))
			{
				object->reference_count = 1;
			}
			else
			{
				// Calling the deleting destructor directly avoids a second null check.
				((c_havok_stream_deletion_view *)object)->destroy(k_havok_destroy_free_storage_flag);
			}
		}
	}
}
