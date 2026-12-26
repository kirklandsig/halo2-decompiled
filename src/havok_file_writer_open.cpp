// @flags /O2 /GL- /GX
// The physics file writer batches writes in a 4 KB buffer.
// A failed open still returns a writer. Check its status.
// The buffered writer retains the file stream, so the factory drops its own reference.
#include "havok_stdio_writer.h"
#include "havok_stream_services.h"
#include "havok_reference.h"

enum
{
	k_havok_file_writer_buffer_size = 0x1000
};

// @retail 0x2d79c0
c_havok_stream_writer *c_havok_file_stream_factory::open_writer(const char *name)
{
	c_havok_stdio_writer *file_stream = new c_havok_stdio_writer(name);
	c_havok_stream_writer *writer = new c_havok_buffered_writer(file_stream, k_havok_file_writer_buffer_size);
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
