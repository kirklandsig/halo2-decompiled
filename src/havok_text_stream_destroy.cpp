// @flags /O2 /GL- /GX
// Havok (third-party physics library): a stream over another stream lets go
// of the stream beneath it when it is destroyed.
#include "stream_holder_2d8e70.h"

bool __cdecl havok_object_is_cache_resident(long value);

class c_havok_stream_deletion_view
{
public:
	virtual void destroy(unsigned int flags) = 0;
};


// Retains a destination stream and writes characters, strings, integers and formatted text to it.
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
				// the deleting destructor, first in the vtable, without the
				// null test `delete` adds
				((c_havok_stream_deletion_view *)object)->destroy(1);
			}
		}
	}
}
