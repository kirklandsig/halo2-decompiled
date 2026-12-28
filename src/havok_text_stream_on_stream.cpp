// @flags /O2 /GL-
// A Havok text stream takes its own reference to an existing destination stream.

#include "havok_text_stream.h"

// @retail 0x2d9090
c_havok_text_stream::c_havok_text_stream(c_havok_referenced_object *object)
{
	destination = object;
	object->reference_count++;
}
