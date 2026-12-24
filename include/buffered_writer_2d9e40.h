// Buffered output to another stream or to caller-owned memory.
#ifndef BUFFERED_WRITER_2D9E40_H
#define BUFFERED_WRITER_2D9E40_H
#include "sized_reference_a9ef0.h"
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
void __cdecl release_stream_storage_2d7860(void *block);

class c_havok_stream_writer : public c_sized_reference_base
{
public:
	virtual s_havok_stream_status status() = 0;
	virtual int write(const void *data, int size) = 0;
	virtual void flush_stream() = 0;
	virtual void query(bool *result);
	virtual long seek(long arg_0, long arg_1);
	virtual long tell() { return -1; }
};
class c_havok_buffered_writer : public c_havok_stream_writer
{
public:
	REFERENCED_NEW_WITH_RELEASE(0x15, void, release_stream_storage_2d7860)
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
#include "../src/havok_buffered_writer_flush.cpp"
#endif
