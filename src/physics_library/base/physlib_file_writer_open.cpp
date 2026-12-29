// @flags /O2 /GL- /GX
// The physics file writer batches writes in a 4 KB buffer.
// A failed open still returns a writer. Check its status.
// The buffered writer retains the file stream, so the factory drops its own reference.
#include "physlib_stdio_writer.h"
#include "physlib_stream_services.h"
#include "physlib_reference.h"

enum
{
	k_physlib_file_writer_buffer_size = 0x1000
};

// Opens a binary file writer for name, wraps it in a 4 KB buffered writer and returns the buffered writer.
// Drops this factory's reference to the file stream because the buffered writer retains it.
// The release takes the same steps as physlib_reference_remove in physlib_reference.h.
// If the count reaches zero, it restores one reference to an object in the loaded map's tag data
// and deletes any other object.
// A failed open still returns a writer. Check its status before writing.
// @retail 0x2d79c0
c_physlib_stream_writer *c_physlib_file_stream_factory::open_writer(const char *name)
{
	c_physlib_stdio_writer *file_stream = new c_physlib_stdio_writer(name);
	c_physlib_stream_writer *writer = new c_physlib_buffered_writer(file_stream, k_physlib_file_writer_buffer_size);
	file_stream->reference_count--;
	if (file_stream->reference_count == 0)
	{
		if (physlib_object_is_cache_resident((long)file_stream))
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
