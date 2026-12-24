// @flags /O2 /GL- /GX
#include "stdio_reader_2d7880.h"
#include "buffered_reader_2d9c00.h"
#include "service_streams_2d8780.h"

bool __cdecl havok_object_is_cache_resident(long value);

// @retail 0x2d7750
c_sized_reference_base *c_havok_file_stream_factory::open_reader(const char *name)
{
	c_havok_stdio_reader *file_stream = new c_havok_stdio_reader(name);
	if (!file_stream->mark_supported())
	{
		c_sized_reference_base *reader = new c_havok_buffered_reader(file_stream, 0x1000);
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
		return reader;
	}
	return file_stream;
}
