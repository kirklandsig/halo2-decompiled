// @flags /O2 /GL-
// Havok (third-party physics library): a buffered stream's flush, passed on.
#include "havok_buffered_writer.h"

// @retail 0x2d9df0
void c_havok_buffered_writer::flush_stream()
{
	flush();
}
