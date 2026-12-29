// @flags /O2 /GL-
// Writing the buffer of a buffered writer out to the stream beneath it. physlib_buffered_writer.h includes this file,
// so that the function can be inlined where it is called.

#ifndef PHYSLIB_BUFFERED_WRITER_INLINE
#define PHYSLIB_BUFFERED_WRITER_INLINE
#include "physlib_buffered_writer.h"

// Returns the number of bytes written, 0 when there is no stream. When the stream takes no more, the buffer
// stays as it was, so a later flush starts again from its first byte.
// @retail 0x2d9ce0
inline int c_physlib_buffered_writer::flush()
{
	if (stream)
	{
		int count = size;
		int written = 0;
		while (written < count)
		{
			int result = stream->write(buffer + written, count - written);
			written += result;
			if (result == 0)
			{
				return written;
			}
		}
		size = 0;
		return written;
	}
	return 0;
}
#endif
