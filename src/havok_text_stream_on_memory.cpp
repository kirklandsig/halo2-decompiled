// @flags /O2 /GL- /GX
// Havok (third-party physics library): a stream holder's deleting destructor,
// and its constructor over a new memory stream on a caller's block.
#include "stream_holder_2d8e70.h"

#include "buffered_writer_2d9e40.h"

// Retains a destination stream and writes characters, strings, integers and formatted text to it.
// @retail 0x2d90b0 deleting c_havok_text_stream

// Retains a destination stream and writes characters, strings, integers and formatted text to it.
// @retail 0x2d90e0
c_havok_text_stream::c_havok_text_stream(char *buffer, long size, s_havok_boolean_flag zero)
{
	stream = (c_havok_referenced_object *)new c_havok_buffered_writer(buffer, size, zero.value);
}
