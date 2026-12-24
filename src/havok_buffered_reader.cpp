// @flags /O2 /GL-
// Havok (third-party physics library): refilling a buffered stream's buffer
// (keeping the bytes after a mark, when there is one, at the same offset
// within a 512-byte block), and reading and skipping bytes in it.
#include "havok_growable_array.h"
#include "havok_string_operations.h"

#include "havok_buffered_reader.h"

// a yes-or-no result returned through a hidden pointer
struct s_havok_reader_state_flag
{
	bool value;

	s_havok_reader_state_flag(bool value_)
	{
		value = value_;
	}
};

// the stream beneath: whether it can still be read (slot 1), and reading
// into a buffer (slot 2), which gives the number of bytes read
class c_havok_readable_source
{
public:
	virtual void slot_0() {}
	virtual s_havok_reader_state_flag slot_1() { return s_havok_reader_state_flag(false); }
	virtual int read(void *buffer, int count) { return 0; }
};

class c_havok_buffered_reader_view
{
public:
	char unknown0[8];
	c_havok_readable_source *source;
	char *buffer;
	int position;
	int end;
	int capacity;
	// where the bytes to keep start, -1 for none, and how many may be kept
	int mark;
	int mark_limit;

	// refills the buffer; nonzero when nothing more could be read
	int havok_buffered_reader_refill();
};

// the bytes after the mark are moved to the start of the block they lie in,
// so that they end on a block boundary; the space that is left is then read
// from the stream
// @retail 0x2d9850
int c_havok_buffered_reader_view::havok_buffered_reader_refill()
{
	if (!source->slot_1().value)
	{
		return 1;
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
		int partial = kept % 512;
		int start = partial ? 512 - partial : 0;
		havok_memory_move_bytes(buffer + start, buffer + mark, kept);
		mark = start;
		int blocks = kept / 512 + (partial != 0);
		position = blocks * 512;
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
	return 0;
}

// The refill operation views only the underlying reader's status and read slots.
inline int c_havok_buffered_reader::havok_buffered_reader_refill()
{
	return ((c_havok_buffered_reader_view *)this)->havok_buffered_reader_refill();
}

// copies `count` bytes out; returns how many were copied, fewer when the
// stream ran out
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

// skips `count` bytes; returns how many were skipped, fewer when the stream
// ran out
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
