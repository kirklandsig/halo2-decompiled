// @flags /O2 /GL-
// The base stream writer reports that it does not support seeking.
#include "havok_buffered_writer.h"

// @retail 0x2fe820
void c_havok_stream_writer::query(bool *result)
{
    *result = false;
}
