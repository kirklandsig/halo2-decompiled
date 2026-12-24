// @flags /O2 /Ob1 /GL- /GX
// A binary file reader with a saved seek position and one-byte status.
#include "stdio_reader_2d7880.h"
// Reads a file through standard I/O and supports seeking, marking and rewinding.
// @retail 0x2d7880
c_havok_stdio_reader::c_havok_stdio_reader(const char *name)
	: is_ok(true)
{
	file = fopen(name, "rb");
	is_ok.value = file != 0;
}
// @retail 0x2d78c0
long c_havok_stdio_reader::set_mark(long limit)
{
	saved_position = tell();
	return saved_position == -1;
}
// @retail 0x2d78e0
long c_havok_stdio_reader::rewind_mark()
{
	return seek(saved_position, 0);
}
// @retail 0x2d78f0
int c_havok_stdio_reader::read(void *data, int count)
{
	int done = (int)fread(data, 1, count, file);
	if (done <= 0)
	{
		is_ok.value = false;
	}
	return done;
}
// @retail 0x2d7920
s_havok_stream_status c_havok_stdio_reader::status()
{
	return is_ok;
}
// @retail 0x2d7930
long c_havok_stdio_reader::seek(long offset, long origin)
{
	return fseek(file, offset, origin) != 0;
}
// @retail 0x2d7950
long c_havok_stdio_reader::tell()
{
	return ftell(file);
}
// Reads a file through standard I/O and supports seeking, marking and rewinding.
// @retail 0x2d7990
c_havok_stdio_reader::~c_havok_stdio_reader()
{
	if (file)
	{
		fclose(file);
	}
}
// @retail 0x2d7960 deleting c_havok_stdio_reader
