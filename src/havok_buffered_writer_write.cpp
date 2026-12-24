// @flags /O2 /GL-
// Havok (third-party physics library): writing bytes into a buffered writer, which passes its buffer on to
// the stream beneath it each time it fills.

void __cdecl havok_memory_copy_bytes(void *destination, void const *source, long count);

#include "havok_buffered_writer.h"

// Returns the number of bytes taken. That is less than count when a full buffer cannot be written out whole,
// as in a writer into memory, which has no stream.
// @retail 0x2d9d30
int c_havok_buffered_writer::write(void const *data, int count)
{
	char const *source = (char const *)data;
	int remaining = count;
	int space = capacity - size;
	while (remaining > space)
	{
		havok_memory_copy_bytes(buffer + size, source, space);
		source += space;
		size += space;
		remaining -= space;
		int pending = size;
		if (flush() != pending)
		{
			return count - remaining;
		}
		space = capacity - size;
	}
	havok_memory_copy_bytes(buffer + size, source, remaining);
	size += remaining;
	return count;
}
