// Havok (third-party physics library): the interface of the streams that are written to, and a writer that
// collects its bytes in a buffer for another stream or puts them into memory of the caller.
#ifndef HAVOK_BUFFERED_WRITER_H
#define HAVOK_BUFFERED_WRITER_H
#include "havok_sized_reference.h"

// Streams return their status in a struct to match the original's code.
struct s_havok_stream_status
{
	bool value;
	s_havok_stream_status(bool value_) { value = value_; }
};
class c_havok_writer_ownership_flag
{
	char value;
public:
	c_havok_writer_ownership_flag(bool value_) : value(value_) {}
	operator bool() const { return value != 0; }
};
void __cdecl havok_stream_free_block(void *block);

class c_havok_stream_writer : public c_sized_reference_base
{
public:
	virtual s_havok_stream_status status() = 0;
	virtual int write(const void *data, int size) = 0;
	virtual void flush_stream() = 0;
	virtual void seek_supported(bool *result);
	virtual long seek(long offset, long origin);
	virtual long tell() { return -1; }
};

// The size field counts buffered bytes. The flush method returns the number the stream accepted.
// With caller-owned storage there is no stream and writes stop at capacity. If zero is true, the writer
// clears the storage and reserves the last byte for a trailing zero.
class c_havok_buffered_writer : public c_havok_stream_writer
{
public:
	REFERENCED_NEW_WITH_RELEASE(0x15, void, havok_stream_free_block)
	c_havok_stream_writer *stream;
	char *buffer;
	int size;
	int capacity;
	c_havok_writer_ownership_flag owns_buffer;
	c_havok_buffered_writer(c_havok_stream_writer *stream_, long capacity_);
	c_havok_buffered_writer(char *storage, long length, bool zero);
	virtual ~c_havok_buffered_writer();
	virtual s_havok_stream_status status();
	virtual int write(const void *data, int count);
	virtual void flush_stream();
	int flush();
};
// Callers need the inline definition of flush to write the buffer directly.
#include "../src/havok_buffered_writer_flush.cpp"
#endif
