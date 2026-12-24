// @flags /O2 /GL-
// Havok (third-party physics library): an object that holds a reference to
// another reference-counted object.
#include "stream_holder_2d8e70.h"

// Retains a destination stream and writes characters, strings, integers and formatted text to it.
// @retail 0x2d9090
c_havok_text_stream::c_havok_text_stream(c_havok_referenced_object *object)
{
	stream = object;
	object->reference_count++;
}
