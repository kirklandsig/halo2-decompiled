#ifndef STREAM_READER_2D9C80_H
#define STREAM_READER_2D9C80_H
#include "buffered_writer_2d9e40.h"
// The ten-slot reader interface, including the existing default skip method.
class c_havok_reader_mark_support
{
	char value;
public:
	c_havok_reader_mark_support(bool value_) : value(value_) {}
	c_havok_reader_mark_support operator!() const { return value == 0; }
	operator bool() const { return value != 0; }
};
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
