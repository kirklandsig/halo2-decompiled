#ifndef HAVOK_BUFFERED_READER_H
#define HAVOK_BUFFERED_READER_H
#include "havok_stream_reader.h"

// Shared declaration of the existing 36-byte buffered reader. Its method
// bodies remain in havok_buffered_reader_lifetime.cpp; no second constructor implementation.
class c_havok_buffered_reader : public c_havok_stream_reader
{
public:
	REFERENCED_NEW_WITH_RELEASE(0x15, void, havok_stream_free_block)
	c_havok_stream_reader *source;
	char *buffer;
	int position;
	int end;
	int capacity;
	int mark;
	int mark_limit;
	c_havok_buffered_reader(c_havok_stream_reader *source_, long size_);
	virtual ~c_havok_buffered_reader();
	virtual s_havok_stream_status status();
	virtual int read(void *destination, int count);
	virtual long skip(long count);
	virtual c_havok_reader_mark_support mark_supported();
	virtual long set_mark(long limit);
	virtual long rewind_mark();
	virtual s_havok_stream_status seek_supported();
	virtual long seek(long offset, long origin);
	virtual long tell();
	int havok_buffered_reader_refill();
};

#include "havok_stream_services.h"
typedef c_havok_file_stream_factory c_havok_file_reader_factory;
#endif
