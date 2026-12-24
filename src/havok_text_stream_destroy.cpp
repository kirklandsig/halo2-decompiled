// @flags /O2 /GL- /GX
// Destroying a text stream releases its reference to the destination stream.

#include "havok_text_stream.h"

bool __cdecl havok_object_is_cache_resident(long value);

class c_havok_stream_deletion_view
{
public:
	virtual void destroy(unsigned int flags) = 0;
};

// A cached destination keeps one reference even after the last writer releases it.
// @retail 0x2d8e70
c_havok_text_stream::~c_havok_text_stream()
{
	c_havok_referenced_object *object = stream;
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
				// The direct call skips a second null check to match the original's code.
				((c_havok_stream_deletion_view *)object)->destroy(1);
			}
		}
	}
}
