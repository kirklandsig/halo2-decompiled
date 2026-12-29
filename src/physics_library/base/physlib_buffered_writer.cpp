// @flags /O2 /GL- /GX
// Making a buffered writer over another stream, and destroying buffered writers of both kinds, over a stream and over
// the caller's memory. physlib_memory_writer.cpp has the constructor for a writer over memory.
#include "physlib_buffered_writer.h"
#include "physlib_reference.h"

enum
{
	k_buffered_writer_alignment = 0x40
};

// Tries to flush once before releasing the stream and freeing any buffer the writer owns.
// Any unwritten bytes in that buffer are lost. A stream in the cache file keeps its last reference.
// @retail 0x2d9e40
c_physlib_buffered_writer::~c_physlib_buffered_writer()
{
	flush();
	c_physlib_stream_writer *object = stream;
	if (object)
	{
		object->reference_count--;
		if (object->reference_count == 0)
		{
			if (physlib_object_is_cache_resident((long)object))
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
		g_physlib_block_allocator->deallocate_aligned(buffer);
	}
}

// @retail 0x2d9ed0 deleting c_physlib_buffered_writer

// Takes a reference to the stream, if there is one, and allocates a buffer of capacity_ bytes, aligned to 64
// bytes.
// @retail 0x2d9f80
c_physlib_buffered_writer::c_physlib_buffered_writer(c_physlib_stream_writer *stream_, long capacity_)
	: stream(stream_), owns_buffer(true)
{
	if (stream)
	{
		stream->reference_count++;
	}
	buffer = (char *)g_physlib_block_allocator->allocate_aligned(k_buffered_writer_alignment, capacity_, k_physlib_stream_memory_class);
	capacity = capacity_;
	size = 0;
}
