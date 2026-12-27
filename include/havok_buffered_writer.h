/* Physics output streams can buffer writes to another stream or stop at the end of a memory buffer. */

#ifndef HAVOK_BUFFERED_WRITER_H
#define HAVOK_BUFFERED_WRITER_H

#include "havok_sized_reference.h"

/* A stream reports whether it can still read or write.
   Streams return their status in a struct to match the original's code. */
struct s_havok_stream_status
{
	bool value;
	s_havok_stream_status(bool value_) { value = value_; }
};

/* Only a writer that allocated its buffer releases it. */
class c_havok_writer_ownership_flag
{
	char value;
public:
	c_havok_writer_ownership_flag(bool value_) : value(value_) {}
	operator bool() const { return value != 0; }
};

/* Gives the stream's memory block back to the allocator if construction fails. */
void __cdecl havok_stream_free_block(void *object);

/* Common interface for physics output streams. Writers start without seek or position support. */
class c_havok_stream_writer : public c_sized_reference_base
{
public:
	virtual s_havok_stream_status status() = 0;
	/* Returns the number of bytes accepted. */
	virtual int write(const void *data, int size) = 0;
	virtual void flush_stream() = 0;
	virtual void seek_supported(bool *result);
	/* The default seek fails with 1 and tell returns -1. */
	virtual long seek(long offset, long origin);
	virtual long tell() { return -1; }
};

/* A buffered writer either retains a stream or fills the caller's memory directly. */
class c_havok_buffered_writer : public c_havok_stream_writer
{
public:
	REFERENCED_NEW_WITH_RELEASE(k_havok_stream_memory_class, void, havok_stream_free_block)
	c_havok_stream_writer *stream;
	char *buffer;
	int size;  /* Buffered bytes. */
	int capacity;  /* Writable bytes, excluding any reserved terminator. */
	c_havok_writer_ownership_flag owns_buffer;

	/* Allocates capacity_ bytes and retains the stream if present. */
	c_havok_buffered_writer(c_havok_stream_writer *stream_, long capacity_);

	/* Sets up a writer that fills the caller's storage directly. The caller keeps ownership.
	   If zero is set, the writer clears all length bytes and reserves the last for a trailing zero. */
	c_havok_buffered_writer(char *storage, long length, bool zero);

	/* Tries one flush before releasing the stream and any owned buffer. */
	virtual ~c_havok_buffered_writer();

	/* Reports stream status, or whether caller storage has room left. */
	virtual s_havok_stream_status status();

	/* Returns the number of bytes accepted. An exact fit leaves the buffer full until the next write or
	   flush. With zero capacity, a nonempty write loops forever. A one-byte memory buffer has zero
	   capacity if the writer reserves that byte for a trailing zero. */
	virtual int write(const void *data, int count);

	/* Calls flush and discards the byte count. Does not call flush_stream on the underlying stream. */
	virtual void flush_stream();

	/* Returns bytes written to the stream, zero without one. A short flush keeps the entire buffer,
	   so the next attempt starts again at the first byte. */
	int flush();
};

/* Callers need the inline definition of flush to write the buffer directly. */
#include "../src/havok_buffered_writer_flush.cpp"

#endif
