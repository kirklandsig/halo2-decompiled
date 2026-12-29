// @flags /O2 /GL-
// A buffered writer flushes when it needs room for more input. A write that exactly fills the buffer leaves it full.

#include "physlib_buffered_writer.h"
#include "physlib_memory_copy.h"

// Returns the number of bytes taken. That is less than count when a full buffer cannot be written out whole,
// as in a writer into memory, which has no stream. With zero capacity, a nonempty write loops forever.
// @retail 0x2d9d30
int c_physlib_buffered_writer::write(void const *data, int count)
{
	char const *source = (char const *)data;
	int remaining = count;
	int space = capacity - size;
	while (remaining > space)
	{
		physlib_memory_copy_bytes(buffer + size, source, space);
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
	physlib_memory_copy_bytes(buffer + size, source, remaining);
	size += remaining;
	return count;
}
