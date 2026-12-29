// @flags /O2 /Ob1 /arch:SSE /Gr
/* Writes and reads the ring buffer that holds the saved game, and the ticks after it, for a joining machine. */

#include "base_definitions.h"
#include "ring_buffer_record.h"
#include <string.h>

// Copies count bytes into the ring buffer at offset, wrapping to the start if needed.
// @retail 0x1a1940
void s_ring_buffer::write_wrapped(long count, long offset, const void *source)
{
	long first_count = size - offset > count ? count : size - offset;
	long wrapped_count = count - first_count;
	if (first_count > 0)
		memcpy(data + offset, source, first_count);
	if (wrapped_count > 0)
		memcpy(data, (const byte *)source + first_count, wrapped_count);
}

// Copies count bytes out of the ring buffer from offset, wrapping to the start if needed.
// @retail 0x1a19a0
void s_ring_buffer::read_wrapped(long offset, long count, void *destination)
{
	long first_count = size - offset > count ? count : size - offset;
	long wrapped_count = count - first_count;
	if (first_count > 0)
		memcpy(destination, data + offset, first_count);
	if (wrapped_count > 0)
		memcpy((byte *)destination + first_count, data, wrapped_count);
}

// Appends count bytes from source to the ring buffer and returns the starting offset of the block.
// Leaves the buffer unchanged and returns NONE if it does not fit.
// @retail 0x1a1900
long s_ring_buffer::write(long count, const void *source)
{
	long result = NONE;

	if (used + count <= size)
	{
		result = (start + used) % size;
		if (count > 0)
			write_wrapped(count, result, source);
		used += count;
	}
	return result;
}
