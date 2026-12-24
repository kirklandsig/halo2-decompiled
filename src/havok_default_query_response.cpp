// @flags /O2 /GL-
// Havok (third-party physics library): reports failure through its
// argument.

#include "buffered_writer_2d9e40.h"

// @retail 0x2fe820
void c_havok_stream_writer::query(bool *result)
{
    *result = false;
}
