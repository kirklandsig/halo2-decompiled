// @flags /O2 /GL- /GX
// Havok (third-party physics library): making and destroying a buffered reader, and the way in which readers
// without a buffer skip bytes.
#include "havok_buffered_reader.h"

bool __cdecl havok_object_is_cache_resident(long value);

// The first function of every stream: destroys it, and frees its memory if flags is 1.
class c_havok_stream_deletion_view
{
public:
	virtual void destroy(unsigned int flags) = 0;
};

// Drops the reference to the source and frees the buffer. A source that came with the cache file is never
// deleted.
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
				// This is not a plain delete, because the original's code has no test for null here.
				((c_havok_stream_deletion_view *)object)->destroy(1);
			}
		}
	}
	g_havok_block_allocator->release_aligned(buffer);
}

// @retail 0x2d9bd0 deleting c_havok_buffered_reader

// Takes a reference to the source and allocates a buffer of size_ bytes, aligned to 64 bytes. Nothing is read
// yet.
// @retail 0x2d9c00
c_havok_buffered_reader::c_havok_buffered_reader(c_havok_stream_reader *source_, long size_)
	: source(source_), position(0), end(0), capacity(size_), mark(-1), mark_limit(-1)
{
	source_->reference_count++;
	buffer = (char *)g_havok_block_allocator->allocate_aligned(0x40, size_, 0x15);
}

#include "havok_stream_reader.h"

// Skips bytes by reading them, up to 512 at a time. Returns the number of bytes skipped, which is less than
// count if a read returns nothing.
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
