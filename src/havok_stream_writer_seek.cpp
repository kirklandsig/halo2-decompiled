// @flags /O2 /GL-
// Havok (third-party physics library): a method that always returns 1 and
// ignores its two arguments.

#include "havok_buffered_writer.h"

// @retail 0x2d9840
long c_havok_stream_writer::seek(long arg_0, long arg_1)
{
    return 1;
}
