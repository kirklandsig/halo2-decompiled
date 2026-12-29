/* The physics file reader buffers bytes from another stream and can rewind to a mark in the buffer. */

#ifndef PHYSLIB_BUFFERED_READER_H
#define PHYSLIB_BUFFERED_READER_H

#include "physlib_stream_reader.h"

enum e_physlib_stream_result
{
	_physlib_stream_result_ok = 0,
	_physlib_stream_result_failure = 1
};

/* The reader retains its source. All positions in the buffer and the mark limit count bytes.
   While the mark is valid, a refill saves the bytes from the mark up to position for a rewind. */
class c_physlib_buffered_reader : public c_physlib_stream_reader
{
public:
	PHYSLIB_REFERENCED_NEW(k_physlib_stream_memory_class)
	c_physlib_stream_reader *source;
	char *buffer;
	int position;  /* Next unread byte. */
	int end;  /* One past the last buffered byte. */
	int capacity;
	int mark;  /* -1 if there is no mark. */
	int mark_limit;

	/* Creates a buffered reader and takes a reference to source_.
	   The buffer holds size_ bytes and starts on a 64-byte boundary.
	   The first read or skip can trigger a refill. */
	c_physlib_buffered_reader(c_physlib_stream_reader *source_, long size_);
	virtual ~c_physlib_buffered_reader();

	/* Returns a status whose value is true while the buffer has unread bytes or the source is readable. */
	virtual s_physlib_stream_status status();

	/* Returns the number of bytes copied, possibly short if a refill fails. A valid mark at zero
	   can keep a full buffer in place and leave read looping. A valid mark above zero can do the same,
	   because a refill pads the saved bytes to a multiple of 512 and they can then fill the buffer. */
	virtual int read(void *destination, int count);

	/* Skips up to count bytes and returns the number counted as skipped, which is short only if a refill
	   fails. Before a refill the rest of the buffer counts without advancing position, so a failed refill
	   can leave those bytes readable. A positive mark can leave them out of the saved data. With a valid
	   mark at zero, skip can count them again or overwrite unread bytes. If refills keep succeeding
	   but leave the buffer full with no unread bytes, skip loops forever like read. */
	virtual long skip(long count);

	/* Reports support for marks when capacity is nonzero. */
	virtual c_physlib_reader_mark_support mark_supported();

	/* Marks the current position even if limit exceeds capacity. Returns 1 in that case, otherwise 0. */
	virtual long set_mark(long limit);

	/* Returns 0 on rewind or 1 if the mark is absent. Only a refill checks the limit. */
	virtual long rewind_mark();

	/* Returns a status whose value is true if the reader has a source and that source supports seeking. */
	virtual s_physlib_stream_status seek_supported();

	/* Seeks the source and returns 0 on success or 1 on failure.
	   Discards the buffer and mark even on failure. A relative seek starts at the source position. */
	virtual long seek(long offset, long origin);

	/* Position of the next unread byte, or -1 if the source cannot tell. */
	virtual long tell();

	/* Refills the buffer and returns 0 on success. An unreadable source returns 1 before
	   the reader checks the mark. Otherwise the reader drops the mark if position - mark
	   exceeds mark_limit. It returns 0 without reading if the saved bytes fill the buffer.
	   A short read succeeds if it supplies any bytes. An empty read returns 1. */
	int physlib_buffered_reader_refill();
};

#endif
