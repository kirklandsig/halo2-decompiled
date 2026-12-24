// @flags /O2 /GL-
// Havok (third-party physics library): the state and the position of a buffered reader, and its mark.
#include "havok_buffered_reader.h"

// True while there are bytes in the buffer or the source can still be read.
// @retail 0x2d9a20
s_havok_stream_status c_havok_buffered_reader::status()
{
	return s_havok_stream_status(position != end || source->status().value);
}

// @retail 0x2d9a60
c_havok_reader_mark_support c_havok_buffered_reader::mark_supported()
{
	return c_havok_reader_mark_support(capacity != 0);
}

// Marks the current position, to go back to it after up to value bytes. Returns nonzero if that is more than
// the buffer holds; the mark is set all the same.
// @retail 0x2d9a80
long c_havok_buffered_reader::set_mark(long value)
{
	mark = position;
	mark_limit = value;
	return value > capacity;
}

// Goes back to the mark. Returns 0, or 1 if there is no mark.
// @retail 0x2d9aa0
long c_havok_buffered_reader::rewind_mark()
{
	if (mark >= 0) { position = mark; return 0; }
	return 1;
}

// @retail 0x2d9ac0
s_havok_stream_status c_havok_buffered_reader::seek_supported()
{
	return s_havok_stream_status(source && source->seek_supported().value);
}

// Empties the buffer, drops the mark and moves the source. The offset is passed on as it is, so an offset
// from the current position counts from where the source is, behind the bytes that were in the buffer.
// @retail 0x2d9b00
long c_havok_buffered_reader::seek(long offset, long origin)
{
	mark = -1;
	mark_limit = -1;
	position = 0;
	end = 0;
	return source->seek(offset, origin);
}

// Returns the position of the next byte to be read, or -1 if the source does not know its own.
// @retail 0x2d9b20
long c_havok_buffered_reader::tell()
{
	int buffered = end - position;
	int offset = source->tell();
	if (offset >= 0) return offset - buffered;
	return -1;
}
