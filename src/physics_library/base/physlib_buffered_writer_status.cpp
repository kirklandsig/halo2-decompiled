// @flags /O2 /GL-
// A buffered writer reports the underlying stream's status even when its own buffer still has room.

#include "physlib_buffered_writer.h"

// Gives the status of the stream beneath the writer. A writer into memory has no stream and answers true
// until its buffer is full.
// @retail 0x2d9e00
s_physlib_stream_status c_physlib_buffered_writer::status()
{
	return stream ? stream->status() : s_physlib_stream_status(size != capacity);
}
