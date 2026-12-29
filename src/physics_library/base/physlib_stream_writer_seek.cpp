// @flags /O2 /GL-
// The physics library's default writer returns 1 for every seek, regardless of offset or origin, to signal failure.

#include "physlib_buffered_writer.h"

// @retail 0x2d9840
long c_physlib_stream_writer::seek(long offset, long origin)
{
    return 1;
}
