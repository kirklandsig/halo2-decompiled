// @flags /O2 /GL-
// The stream interface discards the byte count from flush. It tries to drain this writer's buffer without
// calling flush_stream on the underlying stream.

#include "havok_buffered_writer.h"

// @retail 0x2d9df0
void c_havok_buffered_writer::flush_stream()
{
	flush();
}
