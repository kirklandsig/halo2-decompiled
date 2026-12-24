// @flags /O2 /GL- /GX
// Havok (third-party physics library): a stream over a caller's memory
// block, optionally zeroed, keeping its last byte back when asked.
#include "buffered_writer_2d9e40.h"

void __cdecl function_2d8de0(void *buffer, int value, unsigned long size);

// @retail 0x2d9f00
buffered_writer_2d9e40::buffered_writer_2d9e40(char *storage, long length, bool zero)
	: stream(0), buffer(storage), size(0), capacity(zero ? length - 1 : length), owns_buffer(false)
{
	if (zero)
	{
		function_2d8de0(storage, 0, length);
	}
}
