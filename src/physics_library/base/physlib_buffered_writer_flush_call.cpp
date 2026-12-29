// @flags /O2 /GL-
// The buffered writer's flush operation for callers using the output stream interface.
// It tries to drain the buffer, discards the byte count and leaves the underlying stream's flush_stream uncalled.

#include "physlib_buffered_writer.h"

// @retail 0x2d9df0
void c_physlib_buffered_writer::flush_stream()
{
	flush();
}
