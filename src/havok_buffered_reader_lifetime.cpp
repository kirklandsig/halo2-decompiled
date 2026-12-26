// @flags /O2 /GL- /GX
// Havok (third-party physics library): making and destroying a buffered reader, and the way in which readers
// without a buffer skip bytes.
#include "havok_buffered_reader.h"
#include "havok_reference.h"

enum e_havok_memory_tag
{
	_havok_memory_tag_stream = 0x15
};

enum
{
	k_deleting_destructor_free_flag = 1,
	k_buffered_reader_alignment = 0x40,
	k_stream_skip_buffer_size = 0x200
};

// The first virtual slot destroys the source. Passing 1 also frees its memory.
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
				// The outer test already established that the source exists. This is not a plain delete, because the
				// original's code has no test for null here.
				((c_havok_stream_deletion_view *)object)->destroy(k_deleting_destructor_free_flag);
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
	buffer = (char *)g_havok_block_allocator->allocate_aligned(k_buffered_reader_alignment, size_, _havok_memory_tag_stream);
}

#include "havok_stream_reader.h"

// Skips bytes by reading them, up to 512 at a time. Returns the number of bytes skipped, which is less than
// count if a read returns nothing.
// @retail 0x2d9c80
long c_havok_stream_reader::skip(long count)
{
	char scratch[k_stream_skip_buffer_size];
	long left = count;
	while (left != 0)
	{
		long chunk = left > k_stream_skip_buffer_size ? k_stream_skip_buffer_size : left;
		long done = read(scratch, chunk);
		if (done == 0)
		{
			break;
		}
		left -= done;
	}
	return count - left;
}
