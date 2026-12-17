// @flags /O2 /GL- /GX
// Havok (third-party physics library): a stream holder's deleting destructor,
// and its constructor over a new memory stream on a caller's block.
#include "stream_holder_2d8e70.h"

#include "buffered_writer_2d9e40.h"

// @retail 0x2d90b0 deleting stream_holder_2d8e70

// @retail 0x2d90e0
stream_holder_2d8e70::stream_holder_2d8e70(char *buffer, long size, flag_2d8e70 zero)
{
	stream = (referenced_2d88a0 *)new buffered_writer_2d9e40(buffer, size, zero.value);
}
