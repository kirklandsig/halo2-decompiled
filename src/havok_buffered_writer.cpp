// @flags /O2 /GL- /GX
// Havok (third-party physics library): making a buffered writer over another stream, and destroying buffered
// writers of either kind.
#include "havok_buffered_writer.h"

bool __cdecl havok_object_is_cache_resident(long value);

// Tries to flush once before releasing the stream and freeing any buffer the writer owns.
// Any unwritten bytes in that buffer are lost. A stream in the cache file keeps its last reference.
// @retail 0x2d9e40
c_havok_buffered_writer::~c_havok_buffered_writer()
{
	flush();
	c_havok_stream_writer *object = stream;
	if (object)
	{
		object->reference_count--;
		if (object->reference_count == 0)
		{
			if (havok_object_is_cache_resident((long)object))
			{
				object->reference_count = 1;
			}
			else
			{
				delete object;
			}
		}
	}
	if (owns_buffer)
	{
		g_havok_block_allocator->release_aligned(buffer);
	}
}

// @retail 0x2d9ed0 deleting c_havok_buffered_writer

// Takes a reference to the stream, if there is one, and allocates a buffer of capacity_ bytes, aligned to 64
// bytes.
// @retail 0x2d9f80
c_havok_buffered_writer::c_havok_buffered_writer(c_havok_stream_writer *stream_, long capacity_)
	: stream(stream_), owns_buffer(true)
{
	if (stream)
	{
		stream->reference_count++;
	}
	buffer = (char *)g_havok_block_allocator->allocate_aligned(0x40, capacity_, 0x15);
	capacity = capacity_;
	size = 0;
}
