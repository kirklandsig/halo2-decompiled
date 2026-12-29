// @flags /O2 /GL- /GX
// A buffered writer can write directly into storage that stays under the caller's ownership.
#include "physlib_buffered_writer.h"
#include "physlib_memory_fill.h"

// Sets up a buffered writer that writes directly into storage owned by the caller.
// Zeroing the buffer also reserves its last byte so the output keeps a trailing zero.
// With zero writable bytes, a nonempty write loops forever.
// @retail 0x2d9f00
c_physlib_buffered_writer::c_physlib_buffered_writer(char *storage, long length, bool zero)
	: stream(0), buffer(storage), size(0), capacity(zero ? length - 1 : length), owns_buffer(false)
{
	if (zero)
	{
		physlib_memory_fill_bytes(storage, 0, length);
	}
}
