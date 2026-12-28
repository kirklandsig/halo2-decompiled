// @flags /O2 /GL- /GX
// A Havok text stream can write directly into a buffer owned by the caller.

#include "havok_text_stream.h"

#include "havok_buffered_writer.h"

// @retail 0x2d90b0 deleting c_havok_text_stream

// Creates a text stream that writes into the caller's buffer.
// If zero is set, the writer clears the buffer and reserves the last byte for the terminator.
// Leave at least one writable byte. A nonempty write loops forever with zero writable bytes.
// @retail 0x2d90e0
c_havok_text_stream::c_havok_text_stream(char *buffer, long size, s_havok_boolean_flag zero)
{
	destination = (c_havok_referenced_object *)new c_havok_buffered_writer(buffer, size, zero.value);
}
