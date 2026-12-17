// Buffered output to another stream or to caller-owned memory.
#ifndef BUFFERED_WRITER_2D9E40_H
#define BUFFERED_WRITER_2D9E40_H
#include "sized_reference_a9ef0.h"
struct bool_2d9e00
{
	bool value;
	bool_2d9e00(bool value_) { value = value_; }
};
class bool_2d9e40
{
	char value;
public:
	bool_2d9e40(bool value_) : value(value_) {}
	operator bool() const { return value != 0; }
};
void __cdecl release_stream_storage_2d7860(void *block);

class stream_writer_2d9e40 : public c_sized_reference_a9ef0
{
public:
	virtual bool_2d9e00 status() = 0;
	virtual int write(const void *data, int size) = 0;
	virtual void flush_stream() = 0;
	virtual void query(bool *result);
	virtual long seek(long arg_0, long arg_1);
	virtual long tell() { return -1; }
};
class buffered_writer_2d9e40 : public stream_writer_2d9e40
{
public:
	REFERENCED_NEW_WITH_RELEASE(0x15, void, release_stream_storage_2d7860)
	stream_writer_2d9e40 *stream;
	char *buffer;
	int size;
	int capacity;
	bool_2d9e40 owns_buffer;
	buffered_writer_2d9e40(stream_writer_2d9e40 *stream_, long capacity_);
	buffered_writer_2d9e40(char *storage, long length, bool zero);
	virtual ~buffered_writer_2d9e40();
	virtual bool_2d9e00 status();
	virtual int write(const void *data, int count);
	virtual void flush_stream();
	int flush();
};
#include "../src/unknown_2d9ce0.cpp"
#endif
