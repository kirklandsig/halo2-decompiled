// @flags /O2 /GL- /GX
// Open a file writer, then wrap it in a 4 KB buffered writer.
#include "stdio_writer_2d7aa0.h"
#include "service_streams_2d8780.h"
bool __cdecl havok_object_is_cache_resident(long value);
// @retail 0x2d79c0
c_havok_stream_writer *c_havok_file_stream_factory::open_writer(const char *name)
{
	c_havok_stdio_writer *file_stream = new c_havok_stdio_writer(name);
	c_havok_stream_writer *writer = new c_havok_buffered_writer(file_stream, 0x1000);
	file_stream->reference_count--;
	if (file_stream->reference_count == 0)
	{
		if (havok_object_is_cache_resident((long)file_stream))
		{
			file_stream->reference_count = 1;
		}
		else
		{
			delete file_stream;
		}
	}
	return writer;
}
