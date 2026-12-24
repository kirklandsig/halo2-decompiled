// @flags /O2 /GL- /GX
// The physics file writer batches writes in a 4 KB buffer.
// The buffered writer retains the file stream, so the factory drops its own reference.
#include "havok_stdio_writer.h"
#include "havok_stream_services.h"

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
