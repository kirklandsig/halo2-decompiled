// The Havok file reader saves one file position so a caller can return to it without buffering the data.
#ifndef HAVOK_STDIO_READER_H
#define HAVOK_STDIO_READER_H
#include <stdio.h>
#include "havok_stream_reader.h"

class c_havok_marked_reader : public c_havok_stream_reader
{
public:
	long saved_position;
	c_havok_marked_reader() : saved_position(-1) {}
};

// The virtual table at 0x411d5c uses c_havok_stream_reader::skip to read and discard bytes.
class c_havok_stdio_reader : public c_havok_marked_reader
{
public:
	REFERENCED_NEW_WITH_RELEASE(0x15, void, havok_stream_free_block)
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
