// @flags /O2 /GL-
// The base stream writer reports that it does not support seeking.
// The transform and shape list agents reuse this false result for their symmetry tests.
#include "havok_buffered_writer.h"

// @retail 0x2fe820
void c_havok_stream_writer::query(bool *result)
{
    *result = false;
}
