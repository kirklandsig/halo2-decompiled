// @flags /O2 /GL- /GX
// Havok (third-party physics library): a stream over another stream with an
// aligned buffer, and a stream's skip, which reads into a 512-byte scratch
// array until the count is used up or a read returns nothing.
#include "buffered_reader_2d9c00.h"

bool __cdecl havok_object_is_cache_resident(long value);

class c_havok_stream_deletion_view
{
public:
	virtual void destroy(unsigned int flags) = 0;
};

// Buffers bytes from an input stream and keeps a marked position for rewinding within a limit.
// @retail 0x2d9b40
c_havok_buffered_reader::~c_havok_buffered_reader()
{
	c_sized_reference_base *object = source;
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
				// the deleting destructor, first in the vtable, without the
				// null test `delete` adds
				((c_havok_stream_deletion_view *)object)->destroy(1);
			}
		}
	}
	g_havok_block_allocator->release_aligned(buffer);
}

// Buffers bytes from an input stream and keeps a marked position for rewinding within a limit.
// @retail 0x2d9bd0 deleting c_havok_buffered_reader

// Buffers bytes from an input stream and keeps a marked position for rewinding within a limit.
// @retail 0x2d9c00
c_havok_buffered_reader::c_havok_buffered_reader(c_havok_stream_reader *source_, long size_)
	: source(source_), position(0), end(0), capacity(size_), mark(-1), mark_limit(-1)
{
	source_->reference_count++;
	buffer = (char *)g_havok_block_allocator->allocate_aligned(0x40, size_, 0x15);
}

#include "stream_reader_2d9c80.h"

// @retail 0x2d9c80
long c_havok_stream_reader::skip(long count)
{
	char scratch[0x200];
	long left = count;
	while (left != 0)
	{
		long chunk = left > 0x200 ? 0x200 : left;
		long done = read(scratch, chunk);
		if (done == 0)
		{
			break;
		}
		left -= done;
	}
	return count - left;
}
