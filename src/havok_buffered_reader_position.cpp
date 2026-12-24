// @flags /O2 /GL-
#include "buffered_reader_2d9c00.h"

// @retail 0x2d9a20
bool_2d9e00 buffered_2d9c00::status()
{
	return bool_2d9e00(position != end || source->status().value);
}
// @retail 0x2d9a60
reader_bool_2d7750 buffered_2d9c00::mark_supported()
{
	return reader_bool_2d7750(capacity != 0);
}
// @retail 0x2d9a80
long buffered_2d9c00::set_mark(long value)
{
	mark = position;
	mark_limit = value;
	return value > capacity;
}
// @retail 0x2d9aa0
long buffered_2d9c00::rewind_mark()
{
	if (mark >= 0) { position = mark; return 0; }
	return 1;
}
// @retail 0x2d9ac0
bool_2d9e00 buffered_2d9c00::seek_supported()
{
	return bool_2d9e00(source && source->seek_supported().value);
}
// @retail 0x2d9b00
long buffered_2d9c00::seek(long offset, long origin)
{
	mark = -1;
	mark_limit = -1;
	position = 0;
	end = 0;
	return source->seek(offset, origin);
}
// @retail 0x2d9b20
long buffered_2d9c00::tell()
{
	int buffered = end - position;
	int offset = source->tell();
	if (offset >= 0) return offset - buffered;
	return -1;
}
