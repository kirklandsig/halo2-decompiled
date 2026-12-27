// @flags /O2 /GL-
// The base stream writer reports that it does not support seeking.
// The transform and shape list agents share this false answer for is_swapped to report that they keep the original body
// order.
#include "havok_buffered_writer.h"

// @retail 0x2fe820
void c_havok_stream_writer::seek_supported(bool *result)
{
	*result = false;
}
