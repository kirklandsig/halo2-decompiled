// @flags /O2 /Ob1 /GL- /GX
// A binary file stream: writing, closing on failure, flushing and seeking.
#include "stdio_writer_2d7aa0.h"
// Writes and flushes a standard I/O file and tracks whether the stream owns it.
// @retail 0x2d7aa0
c_havok_stdio_writer::c_havok_stdio_writer(const char *name)
	: owns_file(true)
{
	file = fopen(name, "wb");
}
// @retail 0x2d7ad0
int c_havok_stdio_writer::write(const void *data, int count)
{
	if (file)
	{
		int written = (int)fwrite(data, 1, count, file);
		if (written <= 0)
		{
			close();
		}
		return written;
	}
	return 0;
}
// @retail 0x2d7b10
void c_havok_stdio_writer::close()
{
	if ((unsigned long)file > 0 && owns_file)
	{
		fclose(file);
	}
	file = 0;
}
// @retail 0x2d7b40
void c_havok_stdio_writer::flush_stream()
{
	if (file)
	{
		fflush(file);
	}
}
// @retail 0x2d7b50
s_havok_stream_status c_havok_stdio_writer::status()
{
	return file != 0;
}
// @retail 0x2d7b70
long c_havok_stdio_writer::seek(long offset, long origin)
{
	return fseek(file, offset, origin) != 0;
}
// @retail 0x2d7b90
long c_havok_stdio_writer::tell()
{
	return ftell(file);
}
// Writes and flushes a standard I/O file and tracks whether the stream owns it.
// @retail 0x2d7bd0
c_havok_stdio_writer::~c_havok_stdio_writer()
{
	if ((unsigned long)file > 0 && owns_file)
	{
		fclose(file);
	}
	file = 0;
}
// @retail 0x2d7ba0 deleting c_havok_stdio_writer
