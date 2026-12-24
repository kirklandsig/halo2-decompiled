// @flags /O2 /GL-
#include "buffered_reader_2d9c00.h"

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
// @retail 0x2d9a80
long c_havok_buffered_reader::set_mark(long value)
{
	mark = position;
	mark_limit = value;
	return value > capacity;
}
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
// @retail 0x2d9b00
long c_havok_buffered_reader::seek(long offset, long origin)
{
	mark = -1;
	mark_limit = -1;
	position = 0;
	end = 0;
	return source->seek(offset, origin);
}
// @retail 0x2d9b20
long c_havok_buffered_reader::tell()
{
	int buffered = end - position;
	int offset = source->tell();
	if (offset >= 0) return offset - buffered;
	return -1;
}
