// @flags /O2 /GL-
// The state and the position of a buffered reader, and its mark.
#include "physlib_buffered_reader.h"

// Returns true while the buffer has unread bytes or the source can still be read.
// @retail 0x2d9a20
s_physlib_stream_status c_physlib_buffered_reader::status()
{
	return s_physlib_stream_status(position != end || source->status().value);
}

// @retail 0x2d9a60
c_physlib_reader_mark_support c_physlib_buffered_reader::mark_supported()
{
	return c_physlib_reader_mark_support(capacity != 0);
}

// Marks the current position. A refill leaves the mark intact if the source is unreadable.
// Otherwise it drops the mark if the reader is more than limit bytes past it.
// rewind_mark only checks for a mark. A limit above capacity returns 1 and still sets the mark.
// @retail 0x2d9a80
long c_physlib_buffered_reader::set_mark(long limit)
{
	mark = position;
	mark_limit = limit;
	return limit > capacity;
}

// Goes back to the mark. Returns 0, or 1 if there is no mark.
// @retail 0x2d9aa0
long c_physlib_buffered_reader::rewind_mark()
{
	if (mark >= 0)
	{
		position = mark;
		return _physlib_stream_result_ok;
	}
	return _physlib_stream_result_failure;
}

// @retail 0x2d9ac0
s_physlib_stream_status c_physlib_buffered_reader::seek_supported()
{
	return s_physlib_stream_status(source && source->seek_supported().value);
}

// Seeks the source to offset from origin and returns its result. Clears the buffer and mark even if the
// seek fails. A relative seek starts at the source position, which is ahead of the reader by the number
// of unread bytes in the buffer.
// @retail 0x2d9b00
long c_physlib_buffered_reader::seek(long offset, long origin)
{
	mark = -1;
	mark_limit = -1;
	position = 0;
	end = 0;
	return source->seek(offset, origin);
}

// Returns the position of the next byte to be read, or -1 if the source does not know its own.
// @retail 0x2d9b20
long c_physlib_buffered_reader::tell()
{
	int unread_bytes = end - position;
	int source_position = source->tell();
	if (source_position >= 0)
		return source_position - unread_bytes;
	return -1;
}
