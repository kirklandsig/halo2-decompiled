#ifndef STDIO_READER_2D7880_H
#define STDIO_READER_2D7880_H
#include <stdio.h>
#include "stream_reader_2d9c80.h"
class c_havok_marked_reader : public c_havok_stream_reader
{
public:
	long saved_position;
	c_havok_marked_reader() : saved_position(-1) {}
};
// Retail table 0x411d5c. The inherited skip slot uses existing retail 2d9c80.
class c_havok_stdio_reader : public c_havok_marked_reader
{
public:
	REFERENCED_NEW_WITH_RELEASE(0x15, void, release_stream_storage_2d7860)
	FILE *file;
	s_havok_stream_status is_ok;
	c_havok_stdio_reader(const char *name);
	virtual ~c_havok_stdio_reader();
	virtual s_havok_stream_status status();
	virtual int read(void *data, int count);
	virtual c_havok_reader_mark_support mark_supported() { return true; }
	virtual long set_mark(long limit);
	virtual long rewind_mark();
	virtual s_havok_stream_status seek_supported() { return true; }
	virtual long seek(long offset, long origin);
	virtual long tell();
};
#endif
