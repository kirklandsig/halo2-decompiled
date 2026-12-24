// @flags /O2 /GL-
// Havok (third-party physics library): writing the buffer of a buffered writer out to the stream beneath it.
// havok_buffered_writer.h includes this file, so that the function can be inlined where it is called.

#ifndef BUFFERED_WRITER_2D9CE0_INLINE
#define BUFFERED_WRITER_2D9CE0_INLINE
#include "havok_buffered_writer.h"

// Returns the number of bytes written, 0 when there is no stream. When the stream takes no more, the buffer
// stays as it was, so a later flush starts again from its first byte.
// @retail 0x2d9ce0
inline int c_havok_buffered_writer::flush()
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
