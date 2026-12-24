// @flags /O2 /GL- /GX
// Havok (third-party physics library): a stream over a caller's memory
// block, optionally zeroed, keeping its last byte back when asked.
#include "buffered_writer_2d9e40.h"

void __cdecl havok_memory_fill_bytes(void *buffer, int value, unsigned long size);

// Accumulates bytes for another output stream or writes them into memory supplied by the caller.
// @retail 0x2d9f00
c_havok_buffered_writer::c_havok_buffered_writer(char *storage, long length, bool zero)
	: stream(0), buffer(storage), size(0), capacity(zero ? length - 1 : length), owns_buffer(false)
{
	if (zero)
	{
		havok_memory_fill_bytes(storage, 0, length);
	}
}
