// Havok stream readers report whether callers can mark a position for later use or seek directly.
#ifndef HAVOK_STREAM_READER_H
#define HAVOK_STREAM_READER_H
#include "havok_buffered_writer.h"

class c_havok_reader_mark_support
{
	char value;
public:
	c_havok_reader_mark_support(bool value_) : value(value_) {}
	c_havok_reader_mark_support operator!() const { return value == 0; }
	operator bool() const { return value != 0; }
};

// The reader has ten virtual slots. By default, skip reads and discards up to 512 bytes at a time
// and returns the number of bytes it actually skipped.
class c_havok_stream_reader : public c_sized_reference_base
{
public:
	virtual s_havok_stream_status status() = 0;
	virtual int read(void *data, int count) = 0;
	virtual long skip(long count);
	virtual c_havok_reader_mark_support mark_supported() = 0;
	virtual long set_mark(long limit) = 0;
	virtual long rewind_mark() = 0;
	virtual s_havok_stream_status seek_supported() = 0;
	virtual long seek(long offset, long origin) = 0;
	virtual long tell() = 0;
};
#endif
