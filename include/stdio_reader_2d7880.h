#ifndef STDIO_READER_2D7880_H
#define STDIO_READER_2D7880_H
#include <stdio.h>
#include "stream_reader_2d9c80.h"
class marked_reader_2d7880 : public reader_2d9c80
{
public:
	long saved_position;
	marked_reader_2d7880() : saved_position(-1) {}
};
// Retail table 0x411d5c. The inherited skip slot uses existing retail 2d9c80.
class stdio_reader_2d7880 : public marked_reader_2d7880
{
public:
	REFERENCED_NEW_WITH_RELEASE(0x15, void, release_stream_storage_2d7860)
	FILE *file;
	bool_2d9e00 is_ok;
	stdio_reader_2d7880(const char *name);
	virtual ~stdio_reader_2d7880();
	virtual bool_2d9e00 status();
	virtual int read(void *data, int count);
	virtual reader_bool_2d7750 mark_supported() { return true; }
	virtual long set_mark(long limit);
	virtual long rewind_mark();
	virtual bool_2d9e00 seek_supported() { return true; }
	virtual long seek(long offset, long origin);
	virtual long tell();
};
#endif
