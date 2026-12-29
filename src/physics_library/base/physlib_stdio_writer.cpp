// @flags /O2 /Ob1 /GL- /GX
// The physics library writes binary files through standard I/O and closes only the files it owns.
// Seek returns zero on success and one on failure.
#include "physlib_stdio_writer.h"

// @retail 0x2d7aa0
c_physlib_stdio_writer::c_physlib_stdio_writer(const char *name)
	: owns_file(true)
{
	file = fopen(name, "wb");
}

// Writes the supplied bytes to the file and returns the number written.
// A short write keeps the stream open if any bytes were written.
// A zero return from fwrite detaches the file and closes it if the writer owns it.
// @retail 0x2d7ad0
int c_physlib_stdio_writer::write(const void *data, int count)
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
void c_physlib_stdio_writer::close()
{
	if ((unsigned long)file > 0 && owns_file)
	{
		fclose(file);
	}
	file = 0;
}

// @retail 0x2d7b40
void c_physlib_stdio_writer::flush_stream()
{
	if (file)
	{
		fflush(file);
	}
}

// @retail 0x2d7b50
s_physlib_stream_status c_physlib_stdio_writer::status()
{
	return file != 0;
}

// @retail 0x2d7b70
long c_physlib_stdio_writer::seek(long offset, long origin)
{
	return fseek(file, offset, origin) != 0;
}

// @retail 0x2d7b90
long c_physlib_stdio_writer::tell()
{
	return ftell(file);
}

// @retail 0x2d7bd0
c_physlib_stdio_writer::~c_physlib_stdio_writer()
{
	if ((unsigned long)file > 0 && owns_file)
	{
		fclose(file);
	}
	file = 0;
}

// @retail 0x2d7ba0 deleting c_physlib_stdio_writer
