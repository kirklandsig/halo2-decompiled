// @flags /O2 /GL- /GX
// The physics stream factory opens files with support for marking and restoring the read position.
// The file reader supports marks directly. The factory adds a 4 KB buffer if a reader lacks them.
#include "havok_stdio_reader.h"
#include "havok_buffered_reader.h"
#include "havok_stream_services.h"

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
