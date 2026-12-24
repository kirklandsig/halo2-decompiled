// Havok (third-party physics library): a reader that takes its bytes from another reader in large pieces, and
// that can go back to a marked position.
#ifndef HAVOK_BUFFERED_READER_H
#define HAVOK_BUFFERED_READER_H
#include "havok_stream_reader.h"

// The bytes from position to end of the buffer are still to be read. mark is the marked position in the
// buffer, or -1. If more than mark_limit bytes were read since the mark when the buffer is filled again, the
// mark is lost. The reader holds a reference to its source.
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
