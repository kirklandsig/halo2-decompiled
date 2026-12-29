// @flags /O2 /GL-
// Reading and skipping bytes in a buffered reader, and filling its buffer again from the source.
#include "physlib_growable_array.h"
#include "physlib_string_operations.h"

#include "physlib_buffered_reader.h"
#include "physlib_memory_copy.h"

#define k_physlib_reader_block_size 512

// status reports whether the source is readable. The read method returns the number of bytes read.
class c_physlib_readable_source
{
public:
	virtual void destructor_slot() {}
	virtual s_physlib_stream_status status() { return s_physlib_stream_status(false); }
	virtual int read(void *buffer, int count) { return 0; }
};

// This view of c_physlib_buffered_reader exposes the source methods used during refill.
class c_physlib_buffered_reader_view
{
public:
	char reference_header[8];
	c_physlib_readable_source *source;
	char *buffer;
	int position;
	int end;
	int capacity;
	int mark;
	int mark_limit;

	int physlib_buffered_reader_refill();
};

// Refills the buffer from the source. While the mark is valid, the bytes from the mark up to the current
// position are saved for a rewind. A positive mark moves them so that they end, and the next read starts, at a
// multiple of 512 bytes from the start of the buffer. Any padding lies in front of them. A mark at zero leaves
// them in place. An unreadable source or an empty read means failure. A short read succeeds, as does a full
// buffer that needs no read.
// @retail 0x2d9850
int c_physlib_buffered_reader_view::physlib_buffered_reader_refill()
{
	if (!source->status().value)
	{
		return _physlib_stream_result_failure;
	}
	if (mark < 0)
	{
		position = 0;
		end = 0;
	}
	else if (position - mark > mark_limit)
	{
		position = 0;
		end = 0;
		mark = -1;
		mark_limit = -1;
	}
	else if (mark > 0)
	{
		int kept = position - mark;
		int partial = kept % k_physlib_reader_block_size;
		int start = partial ? k_physlib_reader_block_size - partial : 0;
		physlib_memory_move_bytes(buffer + start, buffer + mark, kept);
		mark = start;
		int blocks = kept / k_physlib_reader_block_size + (partial != 0);
		position = blocks * k_physlib_reader_block_size;
		end = position;
	}
	int wanted = capacity - end;
	int total = 0;
	while (total < wanted)
	{
		int count = source->read(buffer + position, wanted);
		total += count;
		end += count;
		if (count != wanted)
		{
			return total == 0;
		}
	}
	return _physlib_stream_result_ok;
}

inline int c_physlib_buffered_reader::physlib_buffered_reader_refill()
{
	return ((c_physlib_buffered_reader_view *)this)->physlib_buffered_reader_refill();
}

// Copies bytes from the buffer to the destination, refilling as needed. Returns the number copied even if
// a refill fails. A valid mark can leave the read loop stuck when the saved bytes leave no room.
// @retail 0x2d9940
int c_physlib_buffered_reader::read(void *destination, int count)
{
	char *out = (char *)destination;
	int left = count;
	int available = end - position;
	while (left > available)
	{
		physlib_memory_copy_bytes(out, buffer + position, available);
		out += available;
		left -= available;
		position += available;
		// As in the original, a valid mark at zero can leave a full buffer unchanged and this loop stuck.
		if (physlib_buffered_reader_refill())
		{
			return count - left;
		}
		available = end - position;
	}
	physlib_memory_copy_bytes(out, buffer + position, left);
	position += left;
	return count;
}

// Skips bytes and returns the count. Before a refill it counts the remaining bytes without advancing position,
// so a failed refill can leave them readable. A positive mark can omit skipped bytes from the saved data.
// A valid mark at zero can cause the same bytes to count again or unread bytes to be overwritten.
// @retail 0x2d99d0
long c_physlib_buffered_reader::skip(long count)
{
	int left = count;
	int available = end - position;
	while (left > available)
	{
		left -= available;
		if (physlib_buffered_reader_refill())
		{
			return count - left;
		}
		available = end - position;
	}
	position += left;
	return count;
}
