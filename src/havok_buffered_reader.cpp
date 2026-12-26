// @flags /O2 /GL-
// Havok (third-party physics library): reading and skipping bytes in a buffered reader, and filling its
// buffer again from the source.
#include "havok_growable_array.h"
#include "havok_string_operations.h"

#include "havok_buffered_reader.h"
#include "havok_memory_copy.h"

enum e_havok_stream_result
{
	_havok_stream_result_ok = 0,
	_havok_stream_result_failure = 1
};

#define k_havok_reader_block_size 512

// The source returns its status in a struct to match the original's code.
struct s_havok_reader_state_flag
{
	bool value;

	s_havok_reader_state_flag(bool value_)
	{
		value = value_;
	}
};

// slot_1 reports whether the source is readable. The read method returns the number of bytes read.
class c_havok_readable_source
{
public:
	virtual void slot_0() {}
	virtual s_havok_reader_state_flag slot_1() { return s_havok_reader_state_flag(false); }
	virtual int read(void *buffer, int count) { return 0; }
};

// This view of c_havok_buffered_reader exposes the source methods used during refill.
class c_havok_buffered_reader_view
{
public:
	char unknown0[8];
	c_havok_readable_source *source;
	char *buffer;
	int position;
	int end;
	int capacity;
	int mark;
	int mark_limit;

	int havok_buffered_reader_refill();
};

// Returns 1 if the source is unreadable or supplies no bytes. A short read of at least one byte succeeds.
// Drops a mark past its limit. For a valid mark above zero, move the saved bytes so the next read starts
// at a buffer offset divisible by 512. A valid mark at zero leaves the buffer in place.
// If the saved bytes leave no room, the refill succeeds without reading.
// @retail 0x2d9850
int c_havok_buffered_reader_view::havok_buffered_reader_refill()
{
	if (!source->slot_1().value)
	{
		return _havok_stream_result_failure;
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
		int partial = kept % k_havok_reader_block_size;
		int start = partial ? k_havok_reader_block_size - partial : 0;
		havok_memory_move_bytes(buffer + start, buffer + mark, kept);
		mark = start;
		int blocks = kept / k_havok_reader_block_size + (partial != 0);
		position = blocks * k_havok_reader_block_size;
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
	return _havok_stream_result_ok;
}

inline int c_havok_buffered_reader::havok_buffered_reader_refill()
{
	return ((c_havok_buffered_reader_view *)this)->havok_buffered_reader_refill();
}

// Returns the number of bytes copied so far if a refill fails.
// @retail 0x2d9940
int c_havok_buffered_reader::read(void *destination, int count)
{
	char *out = (char *)destination;
	int left = count;
	int available = end - position;
	while (left > available)
	{
		havok_memory_copy_bytes(out, buffer + position, available);
		out += available;
		left -= available;
		position += available;
		// As in the original, a valid mark at zero can leave a full buffer unchanged and this loop stuck.
		if (havok_buffered_reader_refill())
		{
			return count - left;
		}
		available = end - position;
	}
	havok_memory_copy_bytes(out, buffer + position, left);
	position += left;
	return count;
}

// Counts the remaining buffered bytes as skipped before a refill, but leaves position unchanged.
// A failed refill can therefore count bytes that are still readable. A positive mark can leave
// skipped bytes out of the saved data. With a valid mark at zero, skip can count the same bytes again.
// @retail 0x2d99d0
long c_havok_buffered_reader::skip(long count)
{
	int left = count;
	int available = end - position;
	while (left > available)
	{
		left -= available;
		if (havok_buffered_reader_refill())
		{
			return count - left;
		}
		available = end - position;
	}
	position += left;
	return count;
}
