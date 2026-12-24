// @flags /O2 /GL- /GX
// Havok (third-party physics library): a buffered writing stream's
// constructor, and its destructor, which flushes its buffer, lets go of the stream beneath it and
// frees the buffer when it owns it.
#include "buffered_writer_2d9e40.h"

bool __cdecl havok_object_is_cache_resident(long value);

// Accumulates bytes for another output stream or writes them into memory supplied by the caller.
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

// Accumulates bytes for another output stream or writes them into memory supplied by the caller.
// @retail 0x2d9ed0 deleting c_havok_buffered_writer

// a writer over a stream, which it holds a reference to, with a buffer of
// its own
// An inline logical-value constructor preserves the initialization boundary.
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
