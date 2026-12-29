// @flags /O2 /Ob1 /GL- /GX
// The physics library reads binary files through standard I/O and keeps a one-byte status flag.
#include "physlib_stdio_reader.h"

// The port's stdio.h declares fseek without the origin constants.
#ifndef SEEK_SET
#define SEEK_SET 0
#endif

// @retail 0x2d7880
c_physlib_stdio_reader::c_physlib_stdio_reader(const char *name)
	: is_ok(true)
{
	file = fopen(name, "rb");
	is_ok.value = file != 0;
}

// Saves the current file position for rewind_mark without limiting how far the reader can read.
// Returns zero on success and one on failure. A failed save replaces the previous mark with -1.
// @retail 0x2d78c0
long c_physlib_stdio_reader::set_mark(long limit)
{
	saved_position = tell();
	return saved_position == -1;
}

// @retail 0x2d78e0
long c_physlib_stdio_reader::rewind_mark()
{
	return seek(saved_position, SEEK_SET);
}

// Reads up to count bytes from the file and returns the number read.
// A read that returns no bytes clears the status flag, including at end of file.
// Neither a successful read nor a seek sets it again.
// @retail 0x2d78f0
int c_physlib_stdio_reader::read(void *data, int count)
{
	int done = (int)fread(data, 1, count, file);
	if (done <= 0)
	{
		is_ok.value = false;
	}
	return done;
}

// @retail 0x2d7920
s_physlib_stream_status c_physlib_stdio_reader::status()
{
	return is_ok;
}

// @retail 0x2d7930
long c_physlib_stdio_reader::seek(long offset, long origin)
{
	return fseek(file, offset, origin) != 0;
}

// @retail 0x2d7950
long c_physlib_stdio_reader::tell()
{
	return ftell(file);
}

// @retail 0x2d7990
c_physlib_stdio_reader::~c_physlib_stdio_reader()
{
	if (file)
	{
		fclose(file);
	}
}

// @retail 0x2d7960 deleting c_physlib_stdio_reader
