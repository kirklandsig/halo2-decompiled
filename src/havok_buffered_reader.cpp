// @flags /O2 /GL-
// Havok (third-party physics library): reading and skipping bytes in a buffered reader, and filling its
// buffer again from the source.
#include "havok_growable_array.h"
#include "havok_string_operations.h"

#include "havok_buffered_reader.h"

// a yes-or-no result; a record and not a plain bool to match the original's code
struct s_havok_reader_state_flag
{
	bool value;

	s_havok_reader_state_flag(bool value_)
	{
		value = value_;
	}
};

// The source. slot_1 tells whether it can still be read, and read returns the number of bytes that it read.
class c_havok_readable_source
{
public:
	virtual void slot_0() {}
	virtual s_havok_reader_state_flag slot_1() { return s_havok_reader_state_flag(false); }
	virtual int read(void *buffer, int count) { return 0; }
};

// a c_havok_buffered_reader with its source as seen above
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

// Fills the buffer again after its bytes have been read. Returns nonzero if nothing more could be read. The
// bytes since the mark are kept: they are moved to the front of the buffer, so that they end on a multiple of
// 512 bytes, and the source fills the space behind them. A mark that lies too far back is dropped.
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

inline int c_havok_buffered_reader::havok_buffered_reader_refill()
{
	return ((c_havok_buffered_reader_view *)this)->havok_buffered_reader_refill();
}

// Returns the number of bytes copied, which is less than count only if the source has run out.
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

// Returns the number of bytes skipped, which is less than count only if the source has run out. Unlike read,
// it does not move position to the end before it fills the buffer again, so a mark that is set then no longer
// leads back to the right bytes.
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
