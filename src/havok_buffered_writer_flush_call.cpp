// @flags /O2 /GL-
// Havok (third-party physics library): the flush of a buffered writer that callers reach through the
// interface common to all output streams.

#include "havok_buffered_writer.h"

// Drops the number of bytes that flush returns.
// @retail 0x2d9df0
void c_havok_buffered_writer::flush_stream()
{
	flush();
}
