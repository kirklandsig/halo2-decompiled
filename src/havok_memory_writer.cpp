// @flags /O2 /GL- /GX
// A buffered writer can write directly into storage that stays under the caller's ownership.
#include "havok_buffered_writer.h"

void __cdecl havok_memory_fill_bytes(void *buffer, int value, unsigned long size);

// Zeroing the buffer also reserves its last byte so the output keeps a trailing zero.
// @retail 0x2d9f00
c_havok_buffered_writer::c_havok_buffered_writer(char *storage, long length, bool zero)
	: stream(0), buffer(storage), size(0), capacity(zero ? length - 1 : length), owns_buffer(false)
{
	if (zero)
	{
		havok_memory_fill_bytes(storage, 0, length);
	}
}
