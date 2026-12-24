// @flags /O2 /GL-
// Havok (third-party physics library): a buffered stream's state, from the
// stream beneath it when there is one.

#include "buffered_writer_2d9e40.h"

// @retail 0x2d9e00
s_havok_stream_status c_havok_buffered_writer::status()
{
	return stream ? stream->status() : s_havok_stream_status(size != capacity);
}
