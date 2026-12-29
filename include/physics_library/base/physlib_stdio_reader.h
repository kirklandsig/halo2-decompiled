/* The physics library's file reader saves one file position so a caller can return to it without buffering the data. */

#ifndef PHYSLIB_STDIO_READER_H
#define PHYSLIB_STDIO_READER_H

#include <stdio.h>
#include "physlib_stream_reader.h"

/* The reader keeps one byte position. A failed mark replaces the previous position with -1. */
class c_physlib_marked_reader : public c_physlib_stream_reader
{
public:
	long saved_position;
	c_physlib_marked_reader() : saved_position(-1) {}
};

/* The file factory can use this binary reader directly because it supports marks. */
class c_physlib_stdio_reader : public c_physlib_marked_reader
{
public:
	PHYSLIB_REFERENCED_NEW(k_physlib_stream_memory_class)
	FILE *file;
	s_physlib_stream_status is_ok;

	c_physlib_stdio_reader(const char *name);
	virtual ~c_physlib_stdio_reader();

	/* Reports whether the file opened and no read has returned zero bytes.
	   A failed open still returns a reader. Callers must check its status before using the file.
	   A read of zero bytes clears the status, even when count is zero.
	   Later successful reads and seeks leave it false. */
	virtual s_physlib_stream_status status();

	/* Return the number of bytes read, up to count. */
	virtual int read(void *data, int count);
	virtual c_physlib_reader_mark_support mark_supported() { return true; }

	/* Save the position without a read limit. Both mark operations return zero on success and one on failure. */
	virtual long set_mark(long limit);
	/* Seek from the start to saved_position, even if no mark has been set and the position is -1. */
	virtual long rewind_mark();
	virtual s_physlib_stream_status seek_supported() { return true; }

	/* Seek by a byte offset from the start, current position or end. Return zero on success and one on failure. */
	virtual long seek(long offset, long origin);

	/* Return the byte position or -1 on failure. */
	virtual long tell();
};

#endif
