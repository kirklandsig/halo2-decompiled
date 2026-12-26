/* Havok reads bytes from files and buffered streams. A mark lets a reader go back without seeking. */

#ifndef HAVOK_STREAM_READER_H
#define HAVOK_STREAM_READER_H

#include "havok_buffered_writer.h"

/* The file factory tests this result before adding a buffer for marks. */
class c_havok_reader_mark_support
{
	char value;
public:
	c_havok_reader_mark_support(bool value_) : value(value_) {}
	c_havok_reader_mark_support operator!() const { return value == 0; }
	operator bool() const { return value != 0; }
};

/* A buffered reader takes a reference to its source. Positions and counts are in bytes. */
class c_havok_stream_reader : public c_sized_reference_base
{
public:
	/* A buffered reader stays readable while it has unread bytes or its source is readable. */
	virtual s_havok_stream_status status() = 0;
	/* Returns the number of bytes read into data. Zero stops a skip. */
	virtual int read(void *data, int count) = 0;
	/* Reads and discards up to count bytes in chunks of at most 512. Returns the number skipped. */
	virtual long skip(long count);

	virtual c_havok_reader_mark_support mark_supported() = 0;
	/* Saves the current position. A buffered reader returns 1 if limit exceeds its capacity
	   but still sets the mark. A file reader ignores limit. */
	virtual long set_mark(long limit) = 0;
	/* Returns zero on success, 1 on failure. */
	virtual long rewind_mark() = 0;

	virtual s_havok_stream_status seek_supported() = 0;
	/* Seeks from the start, current position or end. Returns zero on success, 1 on failure. */
	virtual long seek(long offset, long origin) = 0;
	/* Returns the position of the next byte, or -1 if unavailable. */
	virtual long tell() = 0;
};

#endif
