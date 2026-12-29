// @flags /O2 /GL- /GX
// The physics stream factory opens files with support for marking and restoring the read position.
// The file reader supports marks directly. The factory adds a 4 KB buffer if a reader lacks them.
// A failed open still returns a reader. Check its status.
#include "physlib_stdio_reader.h"
#include "physlib_buffered_reader.h"
#include "physlib_stream_services.h"
#include "physlib_reference.h"

enum
{
	k_physlib_file_reader_buffer_size = 0x1000
};

// Opens a binary file reader for name and returns it.
// If the reader does not support marks, wraps it in a 4 KB buffered reader and drops this factory's reference
// to the file stream. The release takes the same steps as physlib_reference_remove in physlib_reference.h.
// If the count reaches zero, it restores one reference to an object in the loaded map's tag data
// and deletes any other object.
// A failed open still returns a reader. Check its status before reading.
// @retail 0x2d7750
c_sized_reference_base *c_physlib_file_stream_factory::open_reader(const char *name)
{
	c_physlib_stdio_reader *file_stream = new c_physlib_stdio_reader(name);
	if (!file_stream->mark_supported())
	{
		c_sized_reference_base *reader = new c_physlib_buffered_reader(file_stream, k_physlib_file_reader_buffer_size);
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
		return reader;
	}
	return file_stream;
}
