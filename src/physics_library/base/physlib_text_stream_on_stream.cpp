// @flags /O2 /GL-
// A text stream takes its own reference to an existing destination stream.

#include "physlib_text_stream.h"

// @retail 0x2d9090
c_physlib_text_stream::c_physlib_text_stream(c_physlib_referenced_object *object)
{
	destination = object;
	object->reference_count++;
}
