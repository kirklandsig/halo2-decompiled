/* The physics library reads bytes from files and buffered streams. To return to a mark, a file
   reader seeks and a buffered reader restores its position in the buffer. */

#ifndef PHYSLIB_STREAM_READER_H
#define PHYSLIB_STREAM_READER_H

#include "physlib_buffered_writer.h"

/* The result of mark_supported. A file reader returns true. A buffered reader returns true if its capacity is nonzero.
   The file factory tests this result and adds a buffer to a reader without marks. */
class c_physlib_reader_mark_support
{
	char value;
public:
	c_physlib_reader_mark_support(bool value_) : value(value_) {}
	c_physlib_reader_mark_support operator!() const { return value == 0; }
	operator bool() const { return value != 0; }
};

/* A buffered reader takes a reference to its source. Positions and counts are in bytes. */
class c_physlib_stream_reader : public c_sized_reference_base
{
public:
	/* Returns a status whose value field is true while the reader counts as readable.
	   A buffered reader stays readable while it has unread bytes or its source is readable.
	   After a zero-byte read a file reader counts as unreadable for good, even after a successful seek. */
	virtual s_physlib_stream_status status() = 0;
	/* Returns the number of bytes read into data. Zero stops a skip. */
	virtual int read(void *data, int count) = 0;
	/* Skips up to count bytes and returns the number skipped. The default implementation
	   reads and discards at most 512 bytes at a time. A buffered reader can count bytes
	   still readable after a failed refill. */
	virtual long skip(long count);

	virtual c_physlib_reader_mark_support mark_supported() = 0;
	/* Saves the current position. A buffered reader sets the mark even if limit exceeds capacity.
	   It returns 1 in that case and 0 otherwise. On refill, an unreadable source leaves the mark
	   intact. Otherwise the reader drops the mark if it has advanced more than limit bytes past it.
	   A file reader ignores limit and returns 1 if it cannot get the position, otherwise 0. */
	virtual long set_mark(long limit) = 0;
	/* Restores the position saved by set_mark. Returns zero on success, 1 on failure. */
	virtual long rewind_mark() = 0;

	virtual s_physlib_stream_status seek_supported() = 0;
	/* Seeks from the start, current position or end. Returns zero on success, 1 on failure.
	   For a seek from the current position, a buffered reader uses the source position,
	   which is ahead by the number of unread bytes. A buffered reader discards its buffer
	   and mark on every seek, even on failure. A file reader keeps its mark. */
	virtual long seek(long offset, long origin) = 0;
	/* Returns the position of the next byte, or -1 if unavailable. */
	virtual long tell() = 0;
};

#endif
